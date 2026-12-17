"""Offline checks for tracked OpenDJI documents. Run at the repository root."""
import argparse
import ast
import hashlib
import os
from pathlib import Path
import re
import subprocess
from urllib.parse import unquote, urlsplit

import flow_index


def git(*args):
    return subprocess.check_output(["git", *args])


def headings(text):
    """Approximate GitHub heading IDs, including suffixes on repeated headings."""
    ids = set(re.findall(r'<(?:a|span) (?:name|id)="([^"]+)"', text))
    for title in re.findall(r"^#{1,6}\s+(.+)$", text, re.M):
        title = re.sub(r"\[([^]]+)\]\([^)]+\)", r"\1", title)
        base = re.sub(r"[^\w -]", "", title.strip().lower()).replace(" ", "-")
        slug = base
        n = 0
        while slug in ids:
            n += 1
            slug = f"{base}-{n}"
        ids.add(slug)
    return ids


def documentation(files):
    pages = {p: re.sub(r"(?ms)^```.*?^```[^\n]*",
                      lambda m: "\n" * m[0].count("\n"), p.read_text())
             for p in files if p.suffix == ".md"}
    anchors = {p: headings(body) for p, body in pages.items()}
    dirs = {parent for p in files for parent in p.parents}
    links = {p: set() for p in pages}
    for page, body in pages.items():
        for number, line in enumerate(body.splitlines(), 1):
            line = re.sub(r"`+[^`]*`+", "", line)
            for raw in re.findall(r"\]\(([^ )]+)|^\s*\[[^]]+\]:\s+(\S+)", line):
                url = urlsplit((raw[0] or raw[1]).strip("<>"))
                if url.scheme or url.netloc:
                    continue
                target = Path(os.path.normpath(page.parent / unquote(url.path))) if url.path else page
                if target in dirs:
                    if target / "README.md" not in pages:
                        links[page].add(target)
                        continue
                    target /= "README.md"
                if target not in files:
                    yield f"{page}:{number} missing {target}"
                elif url.fragment and target in pages and unquote(url.fragment) not in anchors[target]:
                    yield f"{page}:{number} unknown heading {target}#{url.fragment}"
                links[page].add(target)

    for page, body in pages.items():
        parent = page.parent
        if parent.parent == Path("findings") and parent.name != "log" and page.name != "README.md":
            if "Moved to [" not in body and page not in links.get(parent / "README.md", set()):
                yield f"{page} missing from topic index"
        if parent == Path("archive/findings"):
            if not re.search(r"(?i)superseded.*\]\(", body) or not any(
                    str(p).startswith("findings/") for p in links[page]):
                yield f"{page} needs a link to the current finding"
        if str(page).startswith("archive/") and page != Path("archive/README.md"):
            if page not in links.get(Path("archive/README.md"), set()):
                yield f"{page} missing from archive register"

    for folder, catalog in [("apps", "apps"), ("mods/mods", "mods"), ("tools", "tools"),
                            ("findings", "findings"), ("findings/log", "findings")]:
        index = Path(catalog) / ("FINDINGS_LOG.md" if folder.endswith("/log") else "README.md")
        for p in pages:
            is_entry = p.parent.parent == Path(folder) and p.name == "README.md"
            if folder == "findings/log":
                is_entry = p.parent == Path(folder)
            if is_entry and p not in links.get(index, set()):
                yield f"{p} missing from {index}"
    for root, catalog in [("apps", "apps/README.md"), ("mods/mods", "mods/README.md")]:
        for directory in dirs:
            if directory.parent != Path(root):
                continue
            guide = directory / "README.md"
            if (guide if guide in pages else directory) not in links.get(Path(catalog), set()):
                yield f"{directory} missing from {catalog}"

    seen = set()
    todo = [Path("README.md")]
    while todo:
        page = todo.pop()
        if page not in seen:
            seen.add(page)
            todo.extend(links.get(page, set()))
    for page in sorted(pages.keys() - seen):
        if "Moved to [" not in pages[page]:
            yield f"{page} unreachable from README.md"


def stale_paths(files):
    old = re.compile(r"\bdocs/(?:g2-analog|odji-sensor-api|rc-and-motion-usb|windows-field-notes|"
                     r"g2-media|g3-build-support-requirements|n3-recovery-evidence|"
                     r"n3-on-device-storage|elrs-tx-research)\.md\b|\bsparrow2-maskrom-analysis/")
    for p in files:
        if p.suffix in {".md", ".py", ".sh", ".c", ".h", ".js", ".html", ".json"}:
            if p == Path(".github/scripts/check_docs.py") or p in {
                    Path("docs/flow-index.html"), Path("docs/flow-index.json")}:
                continue
            for match in old.finditer(p.read_text(errors="replace")):
                yield f"{p} still references {match[0]}"


def python_body(data):
    tree = ast.parse(data)
    if ast.get_docstring(tree) is not None:
        tree.body.pop(0)
    return ast.dump(tree)


def docs_only(base):
    """Reject product changes, allowing identical raw moves and Python module notes."""
    for line in git("diff", "--summary", base, "HEAD").decode().splitlines():
        if line.strip().startswith("mode change"):
            yield f"Unexpected file mode change: {line}"
    for line in git("diff", "--name-status", "-M", base, "HEAD").decode().splitlines():
        status, *names = line.split("\t")
        name = names[-1]
        if all(n.endswith(".md") for n in names):
            continue
        if status == "R100" and names[0].startswith("findings/sdr/sparrow2-maskrom-analysis/"):
            if name == names[0].replace("sdr/sparrow2-maskrom-analysis/", "reversing/raw/g3-maskrom/"):
                continue
        if status == "R100" and names == ["docs/evidence/g2-19109.json", "findings/mods-and-ui/evidence/g2-19109.json"]:
            continue
        if name in {".github/scripts/check_docs.py", ".github/workflows/docs.yml",
                    ".github/scripts/flow_index.py", "docs/flow-index.json", "findings/o4/data/o4-phy.csv"}:
            continue
        if status == "M" and name == "docs/flow-index.html":
            def template(rev):
                return flow_index.BLOB.sub("", git("show", f"{rev}:{name}").decode())
            before, after = template(base), template("HEAD")
            # Permit only the reviewed English UI migration in addition to data refreshes.
            migration = (
                "804723edc352b4684e9705109bc345d5748143edcad4dd3d4dc31e520ec5e174",
                "1ba159d136641d3c561d5a5f25a28f8f5c339861e9601598513de08bc7d69aae",
            )
            if before == after or tuple(hashlib.sha256(t.encode()).hexdigest()
                                        for t in (before, after)) == migration:
                continue
        if status == "M" and name == ".gitignore":
            old = git("show", f"{base}:{name}")
            if git("show", f"HEAD:{name}") == old.replace(
                    b"\nreference/\n", b"\nreference/\n!/docs/reference/\n", 1):
                continue
        if status == "M" and name.endswith(".py"):
            if python_body(git("show", f"{base}:{name}")) == python_body(git("show", f"HEAD:{name}")):
                continue
        yield f"Unexpected product change in documentation branch: {line}"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--docs-only-base", help="compare committed changes to this base revision")
    args = parser.parse_args()
    files = {Path(p) for p in git("ls-files", "-z").decode().split("\0") if p}
    errors = [*documentation(files), *flow_index.check(), *stale_paths(files)]
    if args.docs_only_base:
        errors.extend(docs_only(args.docs_only_base))
    if errors:
        raise SystemExit("\n".join(sorted(errors)))
    print(f"Checked {sum(p.suffix == '.md' for p in files)} Markdown files and the flow snapshot")
