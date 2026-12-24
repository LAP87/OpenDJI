#!/usr/bin/env python3
"""Build a deterministic offline index of OpenDJI application data flows."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
import unicodedata

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from catalog import FILES, ROWS  # noqa: E402

ROOT = HERE.parents[1]
# Restrict automatic cross-references to these user-facing file contracts.
STATUS = set("""link armed signal_db temp_c frames uptime_s die cpu_busy cpu_usb
cpu_demod cpu_canvas loop_ms in_mbps route ant_mode ant_mask ant_word ant_rms
ant_scan ant_role ant_survey_n ant_survey_best standard detected lines out_h
vsync vsync_gap hsync_hz nom_line line_avg fields snr_db hsync cvbs video_sticky
video_live stall stall_checks air_model air_sw air_hw hold gain_db scan_mask recording""".split())
NOTES = {
    "recording": "1 betyder aktiv, 0 inaktiv. Om uppgift saknas är läget okänt.",
    "frames": "Räknar bildrutor. Räknaren bekräftar ingen lagrad videofil.",
    "uptime_s": "Drifttid för SDR-processen i sekunder.",
    "temp_c": "Temperaturfält i grader Celsius.",
    "signal_db": "Uppskattad signalstyrka.",
    "brightness": "Bildens ljusstyrka. Skärmens bakgrundsbelysning har ett eget fält.",
    "screen_bright": "Skärmens ljusstyrka. Den ingår inte i bildprofilens sex fält.",
    "preset_slot": "Internt index 0–2 för de synliga platserna 1–3.",
    "dvr_quality": "Val i menyn för 4, 6 eller 8 Mbit/s. Den färdiga filmens bithastighet är obekräftad.",
    "dvr_log": "Menyval för mottagningslogg. En skapad CSV-fil har inte verifierats.",
    "dvr_source": "Val mellan skärmbild med gränssnitt och ren FPV-bild.",
    "armed": "Den granskade skrivaren använder ett fast värde. Använd aldrig fältet som besked om verkligt flygläge.",
}
# Module states are reported by the five-file comparison in the reviewed note.
MODULES = [
    ("event_client media_binder", "loadable", "ja", "Händelser och mediekommunikation", "modes"),
    ("storage_manager media_file", "loadable", "ja", "Lagringsval och filhantering", "card dcf"),
    ("media_recorder media_player", "loadable", "ja", "Inspelning och uppspelning", "normal modes"),
    ("duss_dds media_editor mdc_server", "loadable", "nej", "Avstängd i denna konfiguration", "modes"),
    ("aux_service_mode_controller sysmode", "supportable", "ja", "Stöd för lägeshantering", "modes"),
]


def sha(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def source_files(root):
    return {key: (root / path).read_text(encoding="utf-8").splitlines()
            for key, path in FILES.items()}


def locate(src, key, anchor):
    hits = [n for n, line in enumerate(src[key], 1) if anchor in line]
    if len(hits) != 1:
        raise ValueError(f"{FILES[key]} has {len(hits)} matches for {anchor!r}")
    return hits[0]


def reference(src, key, number):
    line = src[key][number - 1].strip()
    return {"file": FILES[key], "line": number, "excerpt": line[:235]}


def block(src, key, header):
    """Only for the named functions in this repository's C formatting style."""
    start = locate(src, key, header)
    stop = src[key].index("}", start)
    return list(enumerate(src[key][start:stop], start + 1))


def fields(lines, pattern):
    hits = {}
    for number, line in lines:
        for name in re.findall(pattern, line):
            hits.setdefault(name, number)
    return hits


def extract_contracts(src):
    # Raw string literals use \n between names. Match a quote or literal \n.
    config_out = fields(block(src, "menu", "int am_settings_format("),
                        r'(?:"|\\n)([a-z_0-9]+)=%')
    config_in = fields(block(src, "menu", "void am_settings_parse("),
                       r'am_get_(?:int|str)\(text, "([a-z_0-9]+)"')
    status_out = fields(block(src, "sdr", "static void write_analog_status("),
                        r'buf_str\(p, "([a-z_0-9]+)=')
    status_in = fields(block(src, "menu", "void am_status_parse("),
                       r'am_(?:get_int|get_str|find_key)\(text, "([a-z_0-9]+)"')
    return config_out, config_in, status_out, status_in


def validate_gaps(src, status_out):
    # If new code changes a negative claim, stop and require a human review.
    daemon = "\n".join(src["sdr"])
    for token in ("record-toggle", "open-gallery", "dvr_quality", "dvr_log", "dvr_source"):
        if token in daemon:
            raise ValueError(f"Review SDR evidence for {token} before rebuilding")
    if "recording" in status_out or re.search(r'["\\]n?recording=', daemon):
        raise ValueError("Review recording status producer before rebuilding")


def field_rows(src, prefix, writers, readers):
    conf = prefix == "conf"
    filename = "analog.conf" if conf else "analog.status"
    source = "menu" if conf else "sdr"
    keys = set(writers) | set(readers)
    examples = {} if conf else {
        key: fields(enumerate(src[key], 1), r'^([a-z_0-9]+)=')
        for key in ("fixture_n3", "fixture_g3")
    }
    if not conf:
        keys &= STATUS
    for name in sorted(keys):
        refs, steps, fixtures = [], [], []
        for role, file_id, mapping, label in [
                ("Skrivare", source, writers, "am_settings_format" if conf else "write_analog_status"),
                ("Läsare", "menu", readers, "am_settings_parse" if conf else "am_status_parse")]:
            if name in mapping:
                refs.append(dict(reference(src, file_id, mapping[name]), role=role))
                steps.append(label)
            else:
                steps.append("?Skrivare ej funnen" if role == "Skrivare" else "Ingen menyläsare hittad")
        for key, data in examples.items():
            if name in data:
                model = key.split("_")[-1].upper()
                refs.append(dict(reference(src, key, data[name]), role=f"Testdata {model}"))
                fixtures.append(model)
        group = "settings" if conf else "status"
        if name.startswith("dvr_"):
            group = "dvr-settings"
        elif not conf and name == "recording":
            group = "feedback"
        elif conf and name in ("brightness", "contrast", "saturation", "aspect", "mirror", "flip", "preset_slot"):
            group = "presets"
        elif conf and name.startswith("bg_"):
            group = "background"
        elif conf and name == "sounds":
            group = "sound"
        desc = ("Skrivning och läsning i menyn finns i koden." if conf else
                "SDR-processen har kod för nyckeln och menyn läser den.")
        if name not in writers:
            desc = "Menyn läser fältet men det saknas i den granskade skrivaren."
        if name not in readers:
            desc = "Skrivaren har kod för fältet. Menyns granskade läsare använder det inte."
        if fixtures:
            desc += " Förekommer i testdata för " + " och ".join(fixtures) + "."
        yield dict(id=prefix + "-" + name, title=name, area=filename, level="Kod",
                   model="OpenDJI", version="", terms=f"{filename} {name} " + " ".join(fixtures),
                   summary=" ".join(filter(None, [NOTES.get(name), desc])),
                   steps=[steps[0], filename, steps[1]], sources=refs, related=[group],
                   gap="Vem skriver värdet?" if name not in writers else "",
                   field={"write": name in writers, "read": name in readers, "fixtures": fixtures})


def module_rows(src):
    for names, flag, value, desc, link in MODULES:
        line = locate(src, "media", "| " + chr(96) + names.split()[0] + chr(96) + ",")
        for name in names.split():
            if name not in src["media"][line-1]:
                raise ValueError(f"Missing evidence for {name}")
            yield dict(id="module-" + name, title=name, area="Mediemoduler", level="Konfiguration",
                       model="N3", version="ZV300 · 01.00.0900 · 29024", terms="dji_media_service.json",
                       summary=f"{desc}. Flaggan {flag} har värdet {value}. Detta visar konfigurationen, inte körstatus.",
                       steps=["dji_media_service.json", name, flag + " = " + value],
                       sources=[reference(src, "media", line)], related=link.split(), gap="")


def g2_module_rows(src):
    """Use only the G2 snapshot's own module entries and flags."""
    evidence = json.loads("\n".join(src["g2data"]))
    if (evidence["product"], evidence["incremental"]) != ("e3t_zv900", "19109"):
        raise ValueError("Unexpected device or build for the G2 catalog")
    descriptions = {name: desc for names, _, _, desc, _ in MODULES
                    for name in names.split()}
    descriptions.update({"duss_dds": "Datadistribution", "media_editor": "Medieredigering"})
    for name, state in evidence["modules"].items():
        if len(state) != 1 or name not in descriptions:
            raise ValueError(f"Review G2 module {name}")
        flag, enabled = next(iter(state.items()))
        if flag not in ("loadable", "supportable") or type(enabled) is not bool:
            raise ValueError(f"Unknown G2 module state for {name}")
        label = "ja" if enabled else "nej"
        line = locate(src, "g2data", f'"{name}": {{')
        value = f'"{flag}": {str(enabled).lower()}'
        if src["g2data"][line].strip() != value:
            raise ValueError(f"Check source location for {name}")
        related = {"media_recorder": "g2-record", "media_player": "g2-product",
                   "storage_manager": "g2-card", "media_file": "g2-dcf"}.get(name)
        yield dict(id="g2-module-" + name, title=name, area="Mediemoduler",
                   level="Konfiguration", model="G2", version="ZV900 · Android 9 · bygge 19109",
                   terms="Goggles 2 dji_media_service.json",
                   summary=f"{descriptions[name]}. Flaggan {flag} har värdet {label}. "
                           "Detta visar konfigurationen i G2. Körstatus har inte kontrollerats.",
                   steps=["dji_media_service.json", name, flag + " = " + label],
                   sources=[reference(src, "g2data", line), reference(src, "g2data", line + 1)],
                   related=([related] if related else []) + ["g2-modes", "module-" + name],
                   gap="")


def build(root=ROOT):
    src = source_files(root)
    config_out, config_in, status_out, status_in = extract_contracts(src)
    if len(config_out) < 30 or not status_in or len(status_out) < 20:
        raise ValueError("Unexpected source layout. Review the field extractors.")
    validate_gaps(src, status_out)
    rows = []
    for template in ROWS:
        row = template.copy()
        row["sources"] = [reference(src, k, locate(src, k, a)) for k, a in row.pop("anchors")]
        rows.append(row)
    rows.extend(module_rows(src))
    rows.extend(g2_module_rows(src))
    rows.extend(field_rows(src, "conf", config_out, config_in))
    rows.extend(field_rows(src, "status", status_out, status_in))
    ids = {r["id"] for r in rows}
    if len(ids) != len(rows):
        raise ValueError("Duplicate record ID")
    for row in rows:
        if set(row["related"]) - ids or not row["sources"]:
            raise ValueError(f"Bad references in {row['id']}")
    # Universal-newline reading keeps the snapshot stable across Git CRLF checkouts.
    hashes = {path: sha((root / path).read_text(encoding="utf-8")) for path in FILES.values()}
    snapshot = sha(json.dumps(hashes, sort_keys=True))[:12]
    return {"schema": 1, "snapshot": snapshot, "flows": len(ROWS), "source_hashes": hashes,
            "records": rows}


def normalized(s):
    folded = unicodedata.normalize("NFKD", s.lower()).encode("ascii", "ignore").decode()
    return " ".join(re.findall("[a-z0-9]+", folded))


def search(data, query):
    needle = normalized(query)
    matches = []
    for row in data["records"]:
        primary = normalized(row["title"])
        other = normalized(" ".join([row["terms"], *row["steps"]]))
        haystack = normalized(" ".join([primary, other, row["summary"], row["model"],
                                        row["version"], row["area"], row["gap"],
                                        *(s["file"] for s in row["sources"])]))
        if all(word in haystack for word in needle.split()):
            # Keep an exact symbol ahead of incidental word matches even if
            # another term, e.g. a model or a build number, narrows the query.
            whole_title = f" {primary} " in f" {needle} "
            matches.append((0 if primary == needle else 1 if whole_title
                            else 2 if needle in primary else 3 if needle in other else 4, row))
    return [r for _, r in sorted(matches, key=lambda pair: pair[0])]


def outputs(data):
    payload = json.dumps(data, ensure_ascii=False, separators=(",", ":"))
    template = (HERE / "index.html").read_text(encoding="utf-8")
    if template.count("__FLOW_DATA__") != 1:
        raise ValueError("Expected one embedded data block")
    html = template.replace("__FLOW_DATA__", payload.replace("<", r"\u003c"))
    return {"flow-index.html": html, "flow-index.json": payload + "\n"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="fail if generated files differ")
    mode.add_argument("--find", metavar="TERM", help="query the current source checkout")
    parser.add_argument("--out", default=ROOT / "docs", type=Path)
    args = parser.parse_args()
    try:
        data = build()
        if args.find:
            hits = search(data, args.find)
            for row in hits:
                print(f"{row['id']}  {row['title']}  [{row['level']}]")
                print("  " + row["summary"])
                print("  " + "  ".join(f"{r['file']}:{r['line']}" for r in row["sources"]))
            return 0 if hits else 1
        stale = []
        for name, body in outputs(data).items():
            target = args.out / name
            if args.check:
                if not target.is_file() or target.read_text(encoding="utf-8") != body:
                    stale.append(name)
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(body, encoding="utf-8", newline="\n")
        if stale:
            print("Stale output: " + ", ".join(stale), file=sys.stderr)
            return 1
        print(f"{len(data['records'])} records, {len(data['source_hashes'])} sources, {data['snapshot']}")
        return 0
    except (OSError, ValueError, KeyError) as exc:
        print(f"Index error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
