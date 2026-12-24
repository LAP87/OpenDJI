# OpenDJI application flow index

Open [the viewer](../../docs/flow-index.html) locally in a browser. The page
includes its own data and has no external dependencies. It can be copied to
another machine. Source links are available from the repository's docs folder.
Each expandable excerpt is embedded, including when using a standalone copy.
The [JSON export](../../docs/flow-index.json) contains the same records.

The Swedish viewer starts with the recording request. Try `record-toggle`,
`recording`, `am_picture_action`, `microSD` or `dvr_quality`. Select **Öppna frågor**
to see unresolved evidence. **Följ sambandet** follows a related record.
**Tillbaka** restores the previous search and filters. A record can be opened
by appending its ID to the local page URL, for example `#card` or `#presets`.
Use `?model=G2#g2` to start with just the Goggles 2 records.

## What is covered

| Group | Scope |
|---|---|
| Reviewed flows | Menu requests, media, preferences, display and application data, backup integrity and remaining recovery questions |
| Media modules | The [N3 media comparison](../../docs/n3-on-device-storage.md) describes 11 entries. The [Goggles 2 snapshot](../../docs/g2-media.md) contains 10. These are configuration flags only. |
| analog.conf | Individual keys in the menu's serializer and parser |
| analog.status | Selected application fields in the SDR status writer and menu parser. Fixture references identify example data only. |

This index is intentionally scoped to application data and media evidence. It
does not inventory all DJI processes or undocumented firmware interfaces.
OpenDJI denotes shared code. G2, N3 and G3 denote product-specific evidence.
An absent reader or writer is a result for the named functions in this tree.
Conditional code can be present without being active in a particular build.

Each reviewed flow has a primary evidence category. **Kod** is source inspection.
**Konfiguration** describes configured behavior. **Dokument** records a prior
report. **Värdtest** is a host-side result. **Enhetsprov** is a device observation
for the stated context. A related record is a navigation link. It does not
by itself prove a call, acknowledgement or completed write.

## Goggles 2

The [sanitized build 19109 snapshot](../../docs/evidence/g2-19109.json) is
an input to the index. The G2 module rows read the flags from that snapshot.
A missing entry is not an explicit false value. Firmware file digests refer
to bytes read from the unit. Source hashes in the generated index refer to
repository files. Only the latter can be recomputed by the offline tests.

## Reproduce the index

Run these commands from the repository root with Python 3.10 or later.
They use only the standard library and local source files.

```sh
python3 -IB tools/flow-index/build.py --find record-toggle
python3 -IB tools/flow-index/test_index.py -v
python3 -IB tools/flow-index/build.py --check
```

The check compares both generated files to a fresh in-memory build. It exits
with status 1 on missing or stale output. The search command reads the source
tree, prints the matching record IDs and locations, and exits with status 1
if it finds no match.

After reviewing any source change, regenerate the two artifacts together.

```sh
python3 -IB tools/flow-index/build.py
python3 -IB tools/flow-index/build.py --check
```

Use `--out PATH` for a separate output directory. Review the diff before
publishing. No connected hardware, product firmware, private archive, Graphify
installation or network access is required to build the index.

## Adding and auditing evidence

1. Add a repository-relative source to `FILES` in [catalog.py](catalog.py).
   In a new record, give a stable ID and cite literal single-line anchors.
   Each anchor must occur on exactly one line of its source file. Pick short
   extracts suitable for inclusion in the offline files.
2. Describe the path in order. Separate steps with ` > `. Prefix an unknown
   step with `?`, name the open question in `gap`, and list related IDs.
   Include product and build only where the evidence supports them.
3. For a newly implemented DVR consumer or producer, review the negative
   claims and corresponding checks in [build.py](build.py) and
   [test_index.py](test_index.py). A new literal in the daemon triggers a
   review. A new component elsewhere still requires a manual review of its
   actual data flow.
4. Review fixtures and counts when the settings schema changes. The field
   extraction recognizes the project's current C formatting and string
   literals. It does not interpret arbitrary C syntax or preprocessor branches.
   A changed field direction may require revising the description too.
5. Regenerate, test and inspect the resulting page. CI runs the same unit tests
   and stale-output check. A successful build never upgrades evidence to a
   hardware observation.

## JSON schema 1

Records contain `id`, `area`, `title`, `level`, `model`, `version`, `summary`,
`steps`, `sources`, `related`, `gap` and search `terms`. Each source has a path,
a one-based line number and an excerpt of up to 235 characters. Field records
also give reader and writer flags and fixture labels. The SHA-256 manifest
uses UTF-8 source text with LF endings. The short snapshot ID fingerprints
the manifest, including local changes. It is independent of commit history.
