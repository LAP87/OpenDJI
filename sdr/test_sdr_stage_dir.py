import base64
import os
import shutil
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

SDR_DIR = Path(__file__).resolve().parent


def make_mock_adb(
    tmp_path: Path, log_file: Path, *, push_rc: int = 0, device_info: str = "e3t_zv300"
) -> Path:
    """Create a mock adb script recording invocations and optional base64 stdin payloads."""
    adb_path = tmp_path / "adb"
    script = f"""#!/usr/bin/env python3
import json
import os
import sys
from pathlib import Path

log_file = Path({str(log_file)!r})
args = sys.argv[1:]
stdin_data = ""
if args and args[0] == "shell" and not sys.stdin.isatty():
    stdin_data = sys.stdin.read()

entry = {{"args": args, "stdin": stdin_data}}
with log_file.open("a", encoding="utf-8") as fh:
    fh.write(json.dumps(entry) + "\\n")

if args and args[0] == "push":
    sys.exit({push_rc})
if args and args[0] == "shell" and len(args) > 1 and "getprop ro.product.device" in args[1]:
    print({device_info!r})
sys.exit(0)
"""
    adb_path.write_text(script, encoding="utf-8")
    adb_path.chmod(adb_path.stat().st_mode | stat.S_IXUSR | stat.S_IRUSR)
    return adb_path


def read_adb_log(log_file: Path) -> list[dict]:
    import json

    if not log_file.exists():
        return []
    return [json.loads(line) for line in log_file.read_text(encoding="utf-8").splitlines() if line]


def prepare_sandbox_repo(tmp_path: Path) -> Path:
    """Create an isolated sandbox copy of sdr/ + stub binaries for mock-adb tests."""
    repo = tmp_path / "repo"
    sdr = repo / "sdr"
    mods_build = repo / "mods" / "build"
    sdr.mkdir(parents=True)
    mods_build.mkdir(parents=True)

    for name in ("odji_analog_start.sh", "analog_ctl.sh", "analog_matrix.sh"):
        dst = sdr / name
        shutil.copy2(SDR_DIR / name, dst)
        dst.chmod(dst.stat().st_mode | stat.S_IXUSR)

    (sdr / "s2_ap_hook.bin").write_bytes(b"HOOK_N3")
    (sdr / "s2_ap_hook_g3.bin").write_bytes(b"HOOK_G3")
    (sdr / "s2_usb3_ctl").write_bytes(b"USB3_CTL_ELF")
    (sdr / "s2_sdr_daemon").write_bytes(b"SDR_DAEMON_ELF")
    (mods_build / "mod_sdr_view.so").write_bytes(b"MOD_SDR_VIEW")
    (mods_build / "libodji_loader.so").write_bytes(b"ODJI_LOADER")
    return repo


class TestSdrStageDir(unittest.TestCase):
    def test_shell_scripts_syntax(self) -> None:
        scripts = [
            SDR_DIR / "odji_analog_start.sh",
            SDR_DIR / "analog_ctl.sh",
            SDR_DIR / "analog_matrix.sh",
            SDR_DIR / "build.sh",
            SDR_DIR / "die-usb" / "build.sh",
        ]
        for script in scripts:
            with self.subTest(script=script.name):
                res = subprocess.run(["bash", "-n", str(script)], text=True, capture_output=True)
                self.assertEqual(res.returncode, 0, res.stderr)

    def test_analog_ctl_default_and_custom_odji_dir(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = make_mock_adb(tmp, log_file)
            repo = prepare_sandbox_repo(tmp)
            ctl = str(repo / "sdr" / "analog_ctl.sh")

            env_default = {**os.environ, "ADB": str(mock_adb)}
            env_default.pop("ODJI_DIR", None)
            r1 = subprocess.run([ctl, "status"], env=env_default, text=True, capture_output=True)
            self.assertEqual(r1.returncode, 0, r1.stderr)
            r2 = subprocess.run([ctl, "route", "host8"], env=env_default, text=True, capture_output=True)
            self.assertEqual(r2.returncode, 0, r2.stderr)

            env_custom = {**env_default, "ODJI_DIR": "/data/local/odji"}
            r3 = subprocess.run([ctl, "status"], env=env_custom, text=True, capture_output=True)
            self.assertEqual(r3.returncode, 0, r3.stderr)
            r4 = subprocess.run([ctl, "route", "host8"], env=env_custom, text=True, capture_output=True)
            self.assertEqual(r4.returncode, 0, r4.stderr)

            entries = read_adb_log(log_file)
            self.assertEqual(len(entries), 4)
            self.assertIn("/data/local/tmp/odji/analog.status", entries[0]["args"][1])
            self.assertIn("/data/local/tmp/odji/analog.cmd", entries[1]["args"][1])
            self.assertEqual(entries[1]["stdin"], "set-route host8\n")
            self.assertIn("/data/local/odji/analog.status", entries[2]["args"][1])
            self.assertIn("/data/local/odji/analog.cmd", entries[3]["args"][1])
            self.assertEqual(entries[3]["stdin"], "set-route host8\n")

    def test_start_script_status_and_stop_custom_dir(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = make_mock_adb(tmp, log_file)
            repo = prepare_sandbox_repo(tmp)
            start_sh = str(repo / "sdr" / "odji_analog_start.sh")
            env = {**os.environ, "ADB": str(mock_adb)}

            res_status = subprocess.run(
                [start_sh, "--status", "--dir", "/data/local/odji"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res_status.returncode, 0, res_status.stderr)

            res_stop = subprocess.run(
                [start_sh, "--stop", "--dir", "/data/local/odji"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res_stop.returncode, 0, res_stop.stderr)

            entries = read_adb_log(log_file)
            shell_cmds = [e["args"][1] for e in entries if e["args"][0] == "shell"]
            self.assertTrue(any("/data/local/odji/analog.status" in c for c in shell_cmds))
            self.assertTrue(
                any(
                    "rm -f /data/local/odji/analog-on /data/local/odji/sdr-canvas.bin" in c
                    for c in shell_cmds
                )
            )

    def test_start_script_skip_bringup_base64_fallback(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = make_mock_adb(tmp, log_file, push_rc=1)
            repo = prepare_sandbox_repo(tmp)
            start_sh = str(repo / "sdr" / "odji_analog_start.sh")
            env = {**os.environ, "ADB": str(mock_adb), "SKIP_SCAN": "1"}

            res = subprocess.run(
                [
                    start_sh,
                    "--skip-bringup",
                    "--stage-dir",
                    "/data/local/odji",
                    "--dir",
                    "/data/local/odji",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)

            entries = read_adb_log(log_file)
            push_cmds = [e["args"] for e in entries if e["args"][0] == "push"]
            self.assertTrue(any(p[2] == "/data/local/odji/s2_usb3_ctl" for p in push_cmds))
            self.assertTrue(any(p[2] == "/data/local/odji/s2_sdr_daemon" for p in push_cmds))

            b64_uploads = {
                e["args"][1]: base64.b64decode(e["stdin"])
                for e in entries
                if e["args"][0] == "shell" and "base64 -d >" in e["args"][1]
            }
            self.assertEqual(
                b64_uploads.get("mkdir -p '/data/local/odji' && base64 -d > '/data/local/odji/s2_usb3_ctl'"),
                b"USB3_CTL_ELF",
            )
            self.assertEqual(
                b64_uploads.get("mkdir -p '/data/local/odji' && base64 -d > '/data/local/odji/s2_sdr_daemon'"),
                b"SDR_DAEMON_ELF",
            )

            shell_cmds = [e["args"][1] for e in entries if e["args"][0] == "shell"]
            self.assertIn("/data/local/odji/s2_usb3_ctl ping", shell_cmds)
            self.assertTrue(
                any(
                    "/data/local/odji/s2_sdr_daemon --daemon --route host16 --ant auto --target n3 --dir /data/local/odji"
                    in c
                    for c in shell_cmds
                )
            )

    def test_start_script_passes_bringup_env(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            env_dump = tmp / "bringup_env.txt"
            mock_adb = make_mock_adb(tmp, log_file)
            repo = prepare_sandbox_repo(tmp)
            stub_bringup = repo / "sdr" / "s2_ap_bringup.py"
            stub_bringup.write_text(
                f"import os, json\n"
                f"with open({str(env_dump)!r}, 'w') as fh:\n"
                f"    json.dump({{k: os.environ.get(k) for k in ('ODJI_STAGE_DIR', 'ODJI_MODEM_VARIANT', 'ODJI_PRODUCT')}}, fh)\n",
                encoding="utf-8",
            )
            start_sh = str(repo / "sdr" / "odji_analog_start.sh")
            env = {**os.environ, "ADB": str(mock_adb), "SKIP_SCAN": "1"}

            res = subprocess.run(
                [
                    start_sh,
                    "--stage-dir",
                    "/data/local/odji",
                    "--variant",
                    "za530_pro",
                    "--product",
                    "e3t_zv902",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)

            import json

            got = json.loads(env_dump.read_text(encoding="utf-8"))
            self.assertEqual(
                got,
                {
                    "ODJI_STAGE_DIR": "/data/local/odji",
                    "ODJI_MODEM_VARIANT": "za530_pro",
                    "ODJI_PRODUCT": "e3t_zv902",
                },
            )

    def test_start_script_auto_stage_dir_for_g3_1600(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = make_mock_adb(
                tmp,
                log_file,
                push_rc=1,
                device_info=(
                    "e3t_zv902\n"
                    "e3t_zv902-userdebug 9 PD1A.180720.031 38460 test-keys\n"
                    "38460\n"
                    "Enforcing\n"
                ),
            )
            repo = prepare_sandbox_repo(tmp)
            start_sh = str(repo / "sdr" / "odji_analog_start.sh")
            env = {**os.environ, "ADB": str(mock_adb), "SKIP_SCAN": "1"}
            res = subprocess.run(
                [start_sh, "--skip-bringup"],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            entries = read_adb_log(log_file)
            shell_cmds = [e["args"][1] for e in entries if e["args"][0] == "shell"]
            self.assertTrue(
                any(
                    "/data/local/odji/s2_sdr_daemon --daemon --route host16 --ant auto --target g3 --dir /data/local/odji"
                    in c
                    for c in shell_cmds
                )
            )
            self.assertTrue(
                any(
                    "/data/local/odji/s2_usb3_ctl ping" in c for c in shell_cmds
                )
            )

    def test_start_script_serial_and_resource_redirect_preload(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = make_mock_adb(tmp, log_file)
            repo = prepare_sandbox_repo(tmp)
            (repo / "mods" / "build" / "mod_resource_redirect.so").write_bytes(b"RR")
            start_sh = str(repo / "sdr" / "odji_analog_start.sh")
            env = {**os.environ, "ADB": str(mock_adb), "SKIP_SCAN": "1"}

            res = subprocess.run(
                [
                    start_sh,
                    "--skip-bringup",
                    "--stage-dir",
                    "/data/local/odji",
                    "--dir",
                    "/data/local/odji",
                    "--serial",
                    "G3SDADB",
                ],
                env=env,
                text=True,
                capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            self.assertIn("mod_resource_redirect.so", res.stdout)

            entries = read_adb_log(log_file)
            self.assertTrue(entries)
            for entry in entries:
                self.assertEqual(entry["args"][:2], ["-s", "G3SDADB"])
            pushes = [e["args"] for e in entries if "push" in e["args"]]
            self.assertTrue(
                any(p[-1] == "/data/local/odji/mods/mod_resource_redirect.so" for p in pushes),
                pushes,
            )

    def test_start_script_rejects_invalid_serial(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            mock_adb = make_mock_adb(tmp, tmp / "adb.jsonl")
            repo = prepare_sandbox_repo(tmp)
            start_sh = str(repo / "sdr" / "odji_analog_start.sh")
            res = subprocess.run(
                [start_sh, "--status", "--serial", "bad;id"],
                env={**os.environ, "ADB": str(mock_adb)},
                text=True,
                capture_output=True,
            )
            self.assertNotEqual(res.returncode, 0)
            self.assertIn("Invalid serial", res.stderr)

    def test_gain_sweep_refuses_non_1400_variants(self) -> None:
        for variant in ("wm1695", "universal", "wa030", "wa530"):
            with self.subTest(variant=variant):
                res = subprocess.run(
                    ["bash", str(SDR_DIR / "gain_sweep.sh")],
                    env={**os.environ, "ODJI_MODEM_VARIANT": variant},
                    text=True,
                    capture_output=True,
                )
                self.assertEqual(res.returncode, 2)
                self.assertIn("G3 1400/za530_pro only", res.stderr)

    def test_start_script_rejects_invalid_dirs(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            log_file = tmp / "adb.jsonl"
            mock_adb = make_mock_adb(tmp, log_file)
            repo = prepare_sandbox_repo(tmp)
            start_sh = str(repo / "sdr" / "odji_analog_start.sh")
            env = {**os.environ, "ADB": str(mock_adb)}

            bad_cases = [
                ("--stage-dir", "relative/path"),
                ("--stage-dir", "/data/local/../etc"),
                ("--dir", "/data/local/odji;id"),
                ("--dir", "/data/local/odji$(id)"),
                ("--dir", "local/odji"),
            ]
            for flag, bad_val in bad_cases:
                with self.subTest(flag=flag, val=bad_val):
                    res = subprocess.run(
                        [start_sh, "--status", flag, bad_val],
                        env=env,
                        text=True,
                        capture_output=True,
                    )
                    self.assertNotEqual(res.returncode, 0)


if __name__ == "__main__":
    unittest.main()
