#!/usr/bin/env python3
"""Exercise restore failures on disposable regular files. No device or input paths."""
import argparse
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from unittest.mock import patch

import safe_restore as sr


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def tool(name):
    return shutil.which(name) or shutil.which(name, path="/usr/sbin:/sbin")


def simulate(*, require_ext4=False):
    """Run the same backup, gate, write and verification code as the CLI."""
    results = {}
    mkfs, fsck = tool("mkfs.ext4"), tool("e2fsck")
    if require_ext4 and not (mkfs and fsck):
        raise RuntimeError("ext4 fixtures require mkfs.ext4 and e2fsck")
    with tempfile.TemporaryDirectory(prefix="odji-recovery-") as tmp:
        root = Path(tmp)
        dev, kit = root / "map", root / "kit"
        dev.mkdir()
        (dev / "slot_suffix").write_text("2")
        target = dev / "vendor.img"
        image = kit / "vendor.img"
        extra = dev / "panic.img"
        extra.write_bytes(b"other partition")

        def command(*args, expected=0):
            output = io.StringIO()
            # Even a regression in argument handling cannot select a real transport.
            with patch.object(sr.sys, "argv", ["safe_restore", *args, "--map", str(dev),
                                               "--adb", str(root / "no-transport")]), \
                    redirect_stdout(output):
                rc = sr.main()
            require(rc == expected, f"unexpected status {rc}: {output.getvalue()}")
            return output.getvalue()

        def restore(expected=0):
            return command("restore", str(kit), "--write", "--partitions",
                           "vendor", "panic", expected=expected)

        original_write = sr.Map.write

        def inject(fault):
            calls = []

            def interrupted(mapping, name, src):
                calls.append(name)
                require(mapping.mapdir == dev and name == "vendor", "unexpected destination")
                if isinstance(fault, int):
                    with target.open("r+b") as out:
                        out.write(good[:fault])
                    raise OSError("simulated interruption")
                original_write(mapping, name, src)
                if fault == "corrupt_readback":
                    with target.open("r+b") as out:
                        out.write(b"!")

            def readback(mapping, name):
                if fault == "lost_readback":
                    raise OSError("readback unavailable")
                yield (mapping.mapdir / f"{name}.img").read_bytes()

            with patch.object(sr.Map, "write", interrupted), patch.object(sr.Map, "read_stream", readback):
                report = restore(expected=2)
            require(calls == ["vendor"] and "DO NOT REBOOT" in report, "failed to stop")
            require(extra.read_bytes() == sentinel, "continued after first failure")
            require(image.read_bytes() == good, "backup changed during restore")

        # Cross a streaming chunk boundary and leave a non-aligned tail.
        good = bytes(range(256)) * 4097 + b"last"
        old = bytes(b ^ 255 for b in good)
        target.write_bytes(good)
        command("backup", "--out", str(kit), "--partitions", "vendor", "panic")
        sentinel = b"x" * extra.stat().st_size
        for offset in (0, 1, len(good) // 2, sr.CHUNK, len(good) - 1, len(good)):
            target.write_bytes(old)
            extra.write_bytes(sentinel)
            inject(offset)
            require(target.read_bytes() == good[:offset] + old[offset:], "unexpected partial write")
            # An independent, deliberate new run, never an implicit retry.
            restore()
            require(target.read_bytes() == good, "failed to restore after interruption")
            results[f"interrupted_at_{offset}"] = "stopped_then_recovered"

        for fault in ("lost_readback", "corrupt_readback"):
            target.write_bytes(old)
            extra.write_bytes(sentinel)
            inject(fault)
            results[fault] = "stopped"

        target.write_bytes(old)
        image.write_bytes(old)
        with patch.object(sr.Map, "write") as writer:
            report = restore(expected=1)
            require("G2" in report and not writer.called, "corrupt source accepted")
        results["damaged_backup"] = "refused"

        if mkfs and fsck:
            # All paths are private, unmounted regular files in this run's directory.
            target.write_bytes(bytes(8 << 20))
            subprocess.run([mkfs, "-q", "-b", "1024", str(target)], check=True,
                           stdin=subprocess.DEVNULL, timeout=30)

            def check_fs(path):
                sr.require_file(path)
                return subprocess.run([fsck, "-f", "-n", str(path)], capture_output=True,
                                      stdin=subprocess.DEVNULL, timeout=30).returncode

            require(check_fs(target) == 0, "ext4 fixture failed initial check")
            command("backup", "--out", str(kit), "--partitions", "vendor", "panic")
            clean = sr.sha256_file(image)
            # The first group descriptor follows the 1 KiB superblock.
            # Flip one allocation bit in its block bitmap, keeping ext4 readable.
            with target.open("r+b") as out:
                out.seek(2048)
                offset = int.from_bytes(out.read(4), "little") * 1024
                require(2048 < offset < target.stat().st_size, "unexpected bitmap offset")
                out.seek(offset)
                changed = out.read(1)[0] ^ 1
                out.seek(offset)
                out.write(bytes([changed]))
            damaged = root / "damaged"
            command("backup", "--out", str(damaged), "--partitions", "vendor")
            command("verify", str(damaged))
            exit_code = check_fs(damaged / "vendor.img")
            require(exit_code & 4, f"expected uncorrected ext4 errors, got {exit_code}")
            results["consistent_hash_broken_ext4"] = "detected_by_e2fsck"
            restore()
            require(sr.sha256_file(target) == clean and check_fs(target) == 0,
                    "restored ext4 image failed validation")
            results["ext4_recovery"] = "hash_and_e2fsck_passed"
        else:
            results["ext4_recovery"] = "skipped_missing_e2fsprogs"
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--require-ext4", action="store_true", help="fail if e2fsprogs is missing")
    print(json.dumps(simulate(require_ext4=parser.parse_args().require_ext4), indent=2))
