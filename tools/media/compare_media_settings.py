#!/usr/bin/env python3
"""Compare already-available DJI media configuration directories offline.

Reads five fixed JSON files per directory. The first directory is the baseline.
Output is JSON. A changed file is a result, a missing or invalid file an error.
No device access, mounting, firmware extraction or installation.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

FILES = (
    "media_storage_conf.json", "recorder_cfg.json", "media_file2.json",
    "media_file2_setting.json", "dji_media_service.json",
)


def differences(a, b, where=""):
    """Yield paths, never the contents of changed fields."""
    if isinstance(a, dict) and isinstance(b, dict):
        for key in sorted(a.keys() | b.keys()):
            field = f"{where}/{key}"
            if key not in a or key not in b:
                yield field
            else:
                yield from differences(a[key], b[key], field)
    elif isinstance(a, list) and isinstance(b, list):
        for i in range(max(len(a), len(b))):
            field = f"{where}/{i}"
            if i >= min(len(a), len(b)):
                yield field
            else:
                yield from differences(a[i], b[i], field)
    elif type(a) is not type(b) or a != b:
        yield where or "/"


def read_config(folder):
    contents, hashes = {}, {}
    for filename in FILES:
        path = folder / filename
        if not path.is_file() or path.is_symlink():
            raise ValueError(f"{path} must be a regular file")
        data = path.read_bytes()
        hashes[filename] = hashlib.sha256(data).hexdigest()
        obj = json.loads(data)
        if not isinstance(obj, dict):
            raise ValueError(f"Expected a JSON object in {path}")
        contents[filename] = obj
    return contents, hashes


def describe(cfg):
    storage, recorder, names, settings, service = (cfg[f] for f in FILES)
    master = storage["master_device"]
    volumes = [
        {"index": row["dev_index"], "type": row["storage_type"],
         "root": row["root"], "master": row["dev_index"] == master,
         "visible": row["visibility"], "check_speed": row["check_speed"]}
        for row in storage["storage_dev_list"]
    ]
    if sum(v["master"] for v in volumes) != 1:
        raise ValueError("Expected one matching master_device entry")
    return {
        "volumes": volumes,
        "modules": {name: {k: v for k, v in spec.items()
                           if k in ("loadable", "supportable")}
                    for name, spec in service["modules"].items()},
        "default_mode": service["modes"].get("default_workmode"),
        "supported_modes": [name for name, spec in service["modes"].items()
                            if isinstance(spec, dict) and spec.get("supportable")],
        "recorders": {entry["Type"]: entry["IsEnable"]
                      for entry in recorder.get("MediaRecorderList", [])}
                     if "MediaRecorderList" in recorder else None,
        "default_sink": recorder.get("RecSink", {}).get("DefaultSink"),
        "video_only": recorder.get("IsVideoOnly"),
        "dcf_start": settings.get("dcf", {}).get("dir_no"),
        "dcf_suffix": next((r.get("dir_postfix") for r in names.get("rules", [])
                            if r.get("name") == "dcf"), None),
    }


def compare(folders):
    results = []
    for index, folder in enumerate(folders):
        cfg, hashes = read_config(folder)
        if index == 0:
            baseline, ref_hashes = cfg, hashes
        changed = {name: list(differences(baseline[name], cfg[name]))
                   for name in FILES if hashes[name] != ref_hashes[name]}
        results.append({"directory": str(folder), "sha256": hashes,
                        "changed_files_vs_first": changed, **describe(cfg)})
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+", help="media JSON directory")
    args = parser.parse_args()
    try:
        results = compare(args.folders)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as e:
        print(f"Cannot compare media settings: {e}", file=sys.stderr)
        return 1
    print(json.dumps(results, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
