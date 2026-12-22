#!/usr/bin/env python3
"""Generate the N3 0900 read-only probe baseline and module symbol policy.

Inputs are the stock N3 fw 0900 / build 29024 production ``Image`` and
``kheaders.ko``. The optional stock FDT is hash-checked when supplied. The
script verifies the recorded image/kheaders/FDT fingerprints, resolves the
symbols used by ``n3_ro_probe.c`` from the image kallsyms table, proves the
blocker #1 witness (``sdhci_dji_ops+0xC8`` points at ``dji_save_tuning``), and
checks every kernel symbol the module calls against the image's export table.

It writes a deterministic C header (numeric baseline constants) and a
``Module.symvers``-style file for ``build_kernel_module.py --symvers``. No
firmware contents or keys are copied; only addresses, offsets and hashes that
are already recorded in the repository findings are emitted.

Usage (paths are local artifacts outside the repository):

    python3 tools/kernel/n3_probe_baseline.py \\
      --image ~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin \\
      --kheaders ~/Projekt/opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko \\
      --fdt ~/.opendji-safe/zv300/gap_run/plaintext/live_n3/fdt_sys.bin
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Dict, Iterable, List, Optional

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import kernel_exports as ke  # noqa: E402

TARGET_LABEL = "N3 e3t_zv300 fw 01.00.0900 build 29024"
EXPECTED_KERNEL_RELEASE = "5.4.123-rt59-g9f5c230d0af7-ab29024"
EXPECTED_VERMAGIC = (
    "5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64"
)
EXPECTED_IMAGE_SHA256 = (
    "f4d5fb7034a3098978cb05f72668cb3d1e87e75060dc811f93b2d9cbc4180e6e"
)
EXPECTED_KHEADERS_SHA256 = (
    "e9bf59546c4cbdb1277d5154aa0647fa546c8df4eaa2c3960c04885e30c2ba6b"
)
EXPECTED_FDT_SHA256 = (
    "e5418dd2be3f920213d1381a81cb84f2ce8ec035913dbbecb5e495607bc9560a"
)

# Symbol names resolved from the production image kallsyms table.
KALLSYMS_SYMBOLS = (
    "_text",
    "_etext",
    "__start_ro_after_init",
    "__end_ro_after_init",
    "sdhci_dji_ops",
    "dji_save_tuning",
    "ramoops_probe",
    "selinux_state",
)

SDHCI_DJI_OPS_SAVE_TUNING_OFFSET = 0xC8

# Kernel exports referenced by n3_ro_probe.c. The value is the expected
# __ksymtab / __ksymtab_gpl license class.
MODULE_EXPORTS = {
    "printk": ke.LICENSE_NON_GPL,
    "register_kprobe": ke.LICENSE_GPL_ONLY,
    "unregister_kprobe": ke.LICENSE_GPL_ONLY,
    "probe_kernel_read": ke.LICENSE_GPL_ONLY,
    "of_find_compatible_node": ke.LICENSE_NON_GPL,
    "of_get_child_by_name": ke.LICENSE_NON_GPL,
    "of_find_property": ke.LICENSE_NON_GPL,
    "of_find_device_by_node": ke.LICENSE_NON_GPL,
    "put_device": ke.LICENSE_GPL_ONLY,
    "pm_runtime_get_if_in_use": ke.LICENSE_GPL_ONLY,
    "of_clk_get_by_name": ke.LICENSE_NON_GPL,
    "__clk_is_enabled": ke.LICENSE_GPL_ONLY,
    "clk_get_rate": ke.LICENSE_GPL_ONLY,
    "clk_put": ke.LICENSE_NON_GPL,
    "__ioremap": ke.LICENSE_NON_GPL,
    "iounmap": ke.LICENSE_NON_GPL,
    # Compiler/header inlines: arm64 ALTERNATIVE in __raw_readl and
    # -fstack-protector-strong in module functions.
    "arm64_const_caps_ready": ke.LICENSE_NON_GPL,
    "cpu_hwcap_keys": ke.LICENSE_NON_GPL,
    "cpu_hwcaps": ke.LICENSE_NON_GPL,
    "__stack_chk_fail": ke.LICENSE_NON_GPL,
    "__stack_chk_guard": ke.LICENSE_NON_GPL,
}

HEADER_NAME = "n3_probe_baseline.h"
SYMVERS_NAME = "n3_probe_symvers.txt"


class BaselineError(RuntimeError):
    """Input artifact does not match the recorded N3 0900 baseline."""


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _resolve_one_lookup(report: ke.ImageReport, name: str) -> int:
    kallsyms = report.summary.get("kallsyms") or {}
    entries = (kallsyms.get("lookups") or {}).get(name) or []
    if len(entries) != 1:
        raise BaselineError(
            f"symbol {name!r}: expected one kallsyms match, found {len(entries)}"
        )
    return int(entries[0]["address"], 16)


def generate(
    image_path: Path,
    kheaders_path: Path,
    fdt_path: Optional[Path] = None,
) -> Dict[str, object]:
    image_path = Path(image_path)
    kheaders_path = Path(kheaders_path)
    for label, path in (("image", image_path), ("kheaders", kheaders_path)):
        if not path.is_file():
            raise BaselineError(f"{label} not found: {path}")

    image_sha = sha256_file(image_path)
    if image_sha != EXPECTED_IMAGE_SHA256:
        raise BaselineError(
            f"image SHA-256 mismatch: {image_sha} != {EXPECTED_IMAGE_SHA256}"
        )
    kheaders_sha = sha256_file(kheaders_path)
    if kheaders_sha != EXPECTED_KHEADERS_SHA256:
        raise BaselineError(
            f"kheaders SHA-256 mismatch: {kheaders_sha} != {EXPECTED_KHEADERS_SHA256}"
        )

    fdt_sha: Optional[str] = None
    if fdt_path is not None:
        fdt_path = Path(fdt_path)
        if not fdt_path.is_file():
            raise BaselineError(f"fdt not found: {fdt_path}")
        fdt_sha = sha256_file(fdt_path)
        if fdt_sha != EXPECTED_FDT_SHA256:
            raise BaselineError(
                f"FDT SHA-256 mismatch: {fdt_sha} != {EXPECTED_FDT_SHA256}"
            )

    report = ke.parse_image(
        image_path,
        "n3-0900-baseline",
        kheaders_path=kheaders_path,
        kallsyms_lookups=KALLSYMS_SYMBOLS,
    )
    kh = report.kheaders_info
    if kh is None:
        raise BaselineError("kheaders metadata was not parsed")
    if kh.vermagic != EXPECTED_VERMAGIC:
        raise BaselineError(
            f"kheaders vermagic {kh.vermagic!r} != {EXPECTED_VERMAGIC!r}"
        )
    if report.summary.get("linux_version") != EXPECTED_KERNEL_RELEASE:
        raise BaselineError(
            f"image kernel release {report.summary.get('linux_version')!r} "
            f"!= {EXPECTED_KERNEL_RELEASE!r}"
        )

    symbols: Dict[str, int] = {}
    for name in KALLSYMS_SYMBOLS:
        symbols[name] = _resolve_one_lookup(report, name)

    base_va = int(report.summary["kallsyms"]["relative_base"], 16)
    ops_field_va = symbols["sdhci_dji_ops"] + SDHCI_DJI_OPS_SAVE_TUNING_OFFSET
    image_data = image_path.read_bytes()
    field_off = ops_field_va - base_va
    if field_off < 0 or field_off + 8 > len(image_data):
        raise BaselineError(
            f"sdhci_dji_ops+0xC8 offset {field_off:#x} is outside the image"
        )
    field_value = struct.unpack_from("<Q", image_data, field_off)[0]
    if field_value != symbols["dji_save_tuning"]:
        raise BaselineError(
            "blocker #1 witness mismatch: sdhci_dji_ops+0xC8="
            f"0x{field_value:x}, dji_save_tuning=0x{symbols['dji_save_tuning']:x}"
        )
    if field_value == 0:
        raise BaselineError("sdhci_dji_ops+0xC8 tuning-save callback is unexpectedly zero")

    exports = report.export_map()
    export_rows: List[Dict[str, str]] = []
    for name in sorted(MODULE_EXPORTS):
        expected_license = MODULE_EXPORTS[name]
        entry = exports.get(name)
        if entry is None:
            raise BaselineError(f"module export {name!r} is not exported")
        if entry.license != expected_license:
            raise BaselineError(
                f"module export {name!r} is {entry.license}, expected {expected_license}"
            )
        export_rows.append(
            {
                "symbol": name,
                "license": entry.license,
                "value": f"0x{entry.value:016x}",
                "export_type": (
                    "EXPORT_SYMBOL_GPL"
                    if entry.license == ke.LICENSE_GPL_ONLY
                    else "EXPORT_SYMBOL"
                ),
            }
        )

    return {
        "schema": "opendji.n3.sdos_probe_baseline.v1",
        "label": TARGET_LABEL,
        "kernel_release": EXPECTED_KERNEL_RELEASE,
        "vermagic": EXPECTED_VERMAGIC,
        "image_sha256": image_sha,
        "kheaders_sha256": kheaders_sha,
        "fdt_sha256": fdt_sha,
        "relative_base": base_va,
        "symbols": {name: f"0x{value:016x}" for name, value in symbols.items()},
        "sdhci_dji_ops_save_tuning_offset": SDHCI_DJI_OPS_SAVE_TUNING_OFFSET,
        "sdhci_dji_ops_save_tuning_value": f"0x{field_value:016x}",
        "exports": export_rows,
        "counts": report.summary["counts"],
    }


def render_header(baseline: Dict[str, object]) -> str:
    symbols = baseline["symbols"]
    lines = [
        "/* Generated by tools/kernel/n3_probe_baseline.py; do not edit. */",
        "#ifndef N3_PROBE_BASELINE_H",
        "#define N3_PROBE_BASELINE_H",
        "",
        f'#define N3_PROBE_TARGET "{TARGET_LABEL}"',
        f'#define N3_PROBE_KERNEL_RELEASE "{EXPECTED_KERNEL_RELEASE}"',
        f'#define N3_PROBE_IMAGE_SHA256 "{baseline["image_sha256"]}"',
        f'#define N3_PROBE_KHEADERS_SHA256 "{baseline["kheaders_sha256"]}"',
        f'#define N3_PROBE_RELATIVE_BASE 0x{int(baseline["relative_base"]):x}UL',
        "",
        "/* Production image kallsyms addresses (KASLR is not compiled in). */",
    ]
    for name in KALLSYMS_SYMBOLS:
        macro = "N3_PROBE_" + name.lstrip("_").upper()
        if name == "_text":
            macro = "N3_PROBE_TEXT_START"
        elif name == "_etext":
            macro = "N3_PROBE_TEXT_END"
        lines.append(f"#define {macro} {symbols[name]}UL")
    lines.extend(
        [
            "",
            "/* Blocker #1: sdhci_dji_ops+0xC8 holds the tuning-save callback. */",
            f"#define N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_OFFSET "
            f"0x{SDHCI_DJI_OPS_SAVE_TUNING_OFFSET:x}U",
            f"#define N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_VALUE "
            f"{baseline['sdhci_dji_ops_save_tuning_value']}UL",
            "#define N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_FIELD "
            "(N3_PROBE_SDHCI_DJI_OPS + N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_OFFSET)",
            "",
            "#endif /* N3_PROBE_BASELINE_H */",
            "",
        ]
    )
    return "\n".join(lines)


def render_symvers(baseline: Dict[str, object]) -> str:
    lines = [
        "# Generated by tools/kernel/n3_probe_baseline.py; N3 0900 export policy.",
    ]
    for row in baseline["exports"]:
        lines.append(
            "0x00000000\t{symbol}\tvmlinux\t{export_type}".format(**row)
        )
    return "\n".join(lines) + "\n"


def write_outputs(
    baseline: Dict[str, object],
    header_out: Path,
    symvers_out: Path,
    json_out: Optional[Path] = None,
) -> None:
    header_out.parent.mkdir(parents=True, exist_ok=True)
    symvers_out.parent.mkdir(parents=True, exist_ok=True)
    header_out.write_text(render_header(baseline))
    symvers_out.write_text(render_symvers(baseline))
    if json_out is not None:
        json_out.parent.mkdir(parents=True, exist_ok=True)
        json_out.write_text(json.dumps(baseline, indent=2, sort_keys=True) + "\n")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Generate N3 0900 probe baseline header and Module.symvers-style "
            "export policy from local stock artifacts."
        )
    )
    parser.add_argument("--image", required=True, metavar="PATH",
                        help="stock N3 0900 production_kernel_Image.bin")
    parser.add_argument("--kheaders", required=True, metavar="PATH",
                        help="stock N3 0900 kheaders.ko")
    parser.add_argument("--fdt", metavar="PATH",
                        help="stock N3 0900 live FDT (hash-checked when supplied)")
    parser.add_argument("--header-out", default=str(HERE / HEADER_NAME), metavar="PATH",
                        help=f"output header (default: {HERE / HEADER_NAME})")
    parser.add_argument("--symvers-out", default=str(HERE / SYMVERS_NAME), metavar="PATH",
                        help=f"output symvers (default: {HERE / SYMVERS_NAME})")
    parser.add_argument("--json-out", metavar="PATH", help="optional JSON summary")
    return parser


def main(argv: Optional[Iterable[str]] = None) -> int:
    args = build_parser().parse_args(list(argv) if argv is not None else None)
    try:
        baseline = generate(Path(args.image), Path(args.kheaders),
                            Path(args.fdt) if args.fdt else None)
    except (BaselineError, ke.KernelExportError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    write_outputs(baseline, Path(args.header_out), Path(args.symvers_out),
                  Path(args.json_out) if args.json_out else None)
    symbols = baseline["symbols"]
    print(f"baseline: {TARGET_LABEL}")
    print(f"image_sha256: {baseline['image_sha256']}")
    print(f"kheaders_sha256: {baseline['kheaders_sha256']}")
    print(f"fdt_sha256: {baseline['fdt_sha256'] or 'not checked'}")
    print(f"sdhci_dji_ops: {symbols['sdhci_dji_ops']}")
    print(f"dji_save_tuning: {symbols['dji_save_tuning']}")
    print(f"sdhci_dji_ops+0xC8: {baseline['sdhci_dji_ops_save_tuning_value']} (match)")
    print(f"exports: {len(baseline['exports'])} resolved against image")
    print(f"header: {args.header_out}")
    print(f"symvers: {args.symvers_out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
