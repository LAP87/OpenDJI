#!/usr/bin/env python3
"""Check ordinary file I/O in a new disposable subdirectory of a chosen folder.

No device discovery, formatting, mounting, shell commands or executable content.
The CLI checks immediate readback. A bench harness can also supply a callback
that reopens the same medium and returns the new mount point.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import tempfile


def roundtrip(parent: Path, reopen=None) -> dict:
    parent = parent.resolve(strict=True)
    if not parent.is_dir():
        raise NotADirectoryError(parent)
    token = os.urandom(16).hex()
    payload = os.urandom(1024 * 1024 + 17)
    folder = Path(tempfile.mkdtemp(prefix="opendji-check-", dir=parent))
    owned = set()
    result = {"payload_bytes": len(payload), "remounted": False}

    def write_new(name, data):
        with (folder / name).open("xb") as f:
            owned.add(name)
            if f.write(data) != len(data):
                raise OSError("short file write")
            f.flush()
            os.fsync(f.fileno())

    def check(name, data):
        path = folder / name
        if folder.is_symlink() or path.is_symlink() or not path.is_file():
            raise OSError(f"unexpected file type for {name}")
        with path.open("rb") as f:
            actual = f.read(len(data) + 1)
        if len(actual) != len(data) or hashlib.sha256(actual).digest() != hashlib.sha256(data).digest():
            raise OSError(f"size or SHA-256 mismatch for {name}")

    def profile(revision):
        return json.dumps({"test_id": token, "revision": revision, "theme": "dark"}).encode()

    def validate():
        check("profile.json", profile(2))
        check("sample.dat", payload)

    safe_to_clean = True
    try:
        write_new("profile.json", profile(1))
        write_new("sample.dat", payload)
        # A stopped writer leaves only a partial staging file.
        write_new("profile.part", profile(2)[:10])
        check("profile.json", profile(1))
        result["partial_write_preserved_previous"] = True
        (folder / "profile.part").unlink()
        owned.remove("profile.part")
        write_new("profile.part", profile(2))
        check("profile.part", profile(2))
        (folder / "profile.part").replace(folder / "profile.json")
        owned.remove("profile.part")
        validate()
        result["immediate_match"] = True
        if reopen is not None:
            safe_to_clean = False
            root = Path(reopen()).resolve(strict=True)
            folder = root / folder.name
            validate()
            result["remounted"] = True
            safe_to_clean = True
    finally:
        if safe_to_clean and not folder.is_symlink():
            for name in sorted(owned):
                (folder / name).unlink(missing_ok=True)
            folder.rmdir()
    result["test_directory_removed"] = not folder.exists()
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="existing writable folder on the intended medium")
    print(json.dumps(roundtrip(parser.parse_args().folder), indent=2))
