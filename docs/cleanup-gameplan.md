# OpenDJI documentation cleanup gameplan

Proposal only — no repository content is changed by this branch.

**Baseline inspected:** `ae14934` (tracked Markdown: 143 files / 1,425,696 bytes; 650 relative links in tracked Markdown, 0 missing on this working copy, 3 resolving only through the ignored `references/` tree). `references/` and `analysis/` are ignored; `tools/headtrack/` is untracked. There is no `archive/` and no `docs/README.md`; five findings categories have no category README.

---

## 1. Target information architecture

**Rules**
- Maximum **3 Markdown navigation levels below root**: `root → domain/category README → topic page`. Non-navigation storage (`archive/`, monthly logs, raw evidence) may sit at depth 4 and is not horizontally browsed.
- Every level has exactly one entry point.
- Research/evidence never lives in `docs/`; `docs/` is only operator-facing guides and contracts.
- `findings/` is the evidence corpus. Category READMEs are indexes; `LEXICON.md`, `FINDINGS_LOG`/monthly logs, and `FUNCTION_INDEX.md` are **registers**, not competing indexes.
- `archive/` mirrors original paths and is entered only through `archive/README.md`. Archived files are not linked from active indexes except the explicit “superseded by” pointer.

```text
OpenDJI/
├── README.md                         # L0: only repository entry point
├── CONTRIBUTING.md
├── SECURITY.md
├── CHANGELOG.md                      # concise active change log only
├── archive/
│   ├── README.md                     # only archive entry; policy + table
│   └── <original/path>.md            # body preserved; first line "Superseded by X (date)"
├── docs/
│   ├── README.md                     # only docs entry
│   ├── guides/                       # operator-facing how-tos
│   │   ├── g2-analog.md
│   │   ├── rc-and-motion-usb.md
│   │   └── windows-field-notes.md
│   └── reference/
│       └── odji-sensor-api.md
├── findings/
│   ├── README.md                     # only findings entry: category map + status key
│   ├── FINDINGS_LOG.md               # small ledger entry -> monthly files
│   ├── log/
│   │   ├── 2026-11.md
│   │   └── 2026-12.md
│   ├── LEXICON.md                    # lookup glossary/register
│   ├── sdr/{README.md,*.md}
│   ├── root-and-security/{README.md,*.md}
│   ├── protocol/{README.md,*.md}
│   ├── firmware/{README.md,*.md}
│   ├── mods-and-ui/{README.md,*.md}
│   ├── o4/{README.md,*.md}           # O4 plan moves beside O4 evidence
│   ├── digital-video/{README.md,*.md}
│   ├── dsp/{README.md,*.md,data/}
│   └── reversing/
│       ├── README.md                 # short category entry
│       ├── FUNCTION_INDEX.md         # current 34 KB generated matrix
│       ├── index/*.csv.gz
│       └── raw/g3-maskrom/           # old sparrow2-maskrom-analysis tree
├── sdr/README.md                     # existing domain entries for code/tool trees
├── mods/README.md
├── tools/README.md
└── apps/README.md
```

**Level purposes and single entries**

| Level | Purpose | Single entry |
|---|---|---|
| 0 | Orientation, contribution/safety policy | `README.md` |
| 1 | Domain boundary: user docs, evidence, code/tool area, archive | Each domain’s `README.md` |
| 2 | Subject category inside a domain | Category `README.md` |
| 3 | One self-contained topic/page | Topic file; no single-page subdirectories |
| 4 | Raw/derived evidence or archived copy only | Provenance `README.md` or `archive/README.md` |

**Deliberate moves**
- Research reports leave `docs/`:
  - `docs/elrs-tx-research.md` → `findings/sdr/elrs-tx-research.md`
  - `docs/g2-media.md` → `findings/mods-and-ui/g2-media.md` (with `docs/evidence/g2-19109.json`)
  - `docs/g3-build-support-requirements.md` → `findings/firmware/g3-build-support-requirements.md`
  - `docs/n3-on-device-storage.md` → `findings/firmware/n3-on-device-storage.md`
  - `docs/n3-recovery-evidence.md` → `findings/root-and-security/n3-recovery-evidence.md`
- `findings/mobile-otg-aoa.md` merges into `findings/protocol/otg-host-and-field-control.md`.
- `findings/sdr/sparrow2-maskrom-analysis/` becomes `findings/reversing/raw/g3-maskrom/` by pure rename, or stays put if the commit must literally contain only `.md`.
- `findings/root-and-security/o4-airunit-attack-plan.md` moves to `findings/o4/`.

---

## 2. Decision rules: keep / merge / move / archive / delete

| Decision | Use when | Required action |
|---|---|---|
| **Keep** | Unique technical claims, current guide/contract, or scoped negative result; no explicit superseding page | Leave body and status/date markers untouched; ensure it has one category entry |
| **Move** | Content is unique and correct, but belongs to another category/audience | `git mv`, update every inbound relative link and anchor in the same commit; path-only change otherwise |
| **Merge → target** | Two pages answer the same question for the same audience, with substantial overlap | Append source sections **verbatim** to canonical target; preserve all ✅ / ⚠️ / ❌ markers, dates, tables, hashes, addresses and attributions. Archive the source afterward with the superseded line |
| **Archive** | Superseded, historical/rejected, stale procedure, or ambiguous but not safe to delete | Move under `archive/<original path>`; prepend exactly `> Superseded by [<target>](<relative-target>) (YYYY-MM-DD).` to the original body; add to `archive/README.md` |
| **Delete** | Only zero-claim, fully regenerable content: empty stub, accidental duplicate with no unique claims, or generated index identical to target | Must show no inbound link, no markers/dates, no unique identifiers; otherwise archive |

**Tie-breakers, in order**
1. **Evidence wins over tidiness.** Any page with live-verified hardware claims is never deleted; move, merge verbatim, or archive.
2. **Explicit supersession only.** “Older” is not “superseded.” Archive only when a newer dated page explicitly covers the same scope. If scope differs, keep both and cross-link.
3. **Primary subject beats source/author/project type.** Put an O4 root plan in `o4/`, not `root-and-security/`; put raw Ghidra output under `reversing/`.
4. **Move before merge when claims are distinct.** Merge only for actual duplicate scope; never merge unrelated pages to reduce file count.
5. **Keep existing path when otherwise equal** to minimize link churn.
6. **Archive before delete when uncertain.**
7. **One cluster per commit.** If a change would need a second topic commit to stay understandable/revertable, split it.

---

## 3. Ordered phase plan

All helper scripts stay in `/tmp/opencode`, not the repository, to keep the change docs-only.

### Phase 0 — Baseline and claim/link harness (no commits)
```sh
git status --porcelain
git ls-files '*.md' | sort > /tmp/opencode/md-before.txt
git ls-files -z '*.md' | xargs -0 sha256sum > /tmp/opencode/md-sha-before.txt
python3 /tmp/opencode/check_links.py --tracked-only --anchors
python3 /tmp/opencode/claim_fingerprint.py --markers '✅|⚠️|❌' > /tmp/opencode/claims-before.tsv
```
The link checker must test against `git ls-files`, **not** `os.path.exists`, so ignored local trees cannot mask failures.

**Gate:** baseline recorded; `git status` unchanged except pre-existing `?? tools/headtrack/`; 143 tracked Markdown files; 650 relative links; the 3 ignored-tree links identified explicitly; marker/date fingerprint stored.

### Phase 1 — Entry points and index split
Commits, one topic each:
- `docs: add docs entry point and classify guides vs reference`
- `docs: split findings index into category entry points`
- `docs: add archive policy and entry point`
- `docs: repair links into ignored reference tree` (convert the 3 links to literal path text or stable non-repo citations; do not drop surrounding claims)

Move tables from `findings/README.md` into `findings/sdr/README.md`, `root-and-security/README.md`, `protocol/README.md`, `firmware/README.md`, `mods-and-ui/README.md`; keep `o4`, `digital-video`, `dsp` READMEs and add missing pointers. Keep status cells and summaries verbatim.

**Gate:** 0 missing file links against tracked files only; 0 dangling anchors (or documented pre-existing exception); exactly one README in each active domain/category; every one of the 92 findings docs reachable; `findings/README.md` ≤ 6 KB; all old index rows/status cells present in new category READMEs.

### Phase 2 — De-fragment competing registers
Commits:
- `docs: split findings log into monthly ledgers`
- `docs: separate reversing function index from category entry`
- `docs: archive historical changelog detail`

Preserve ledger section order exactly, including repeated `## 2026-12-14` and multiple `## 2026-12-10`/`2026-12-11` headings. Keep `FINDINGS_LOG.md` as a short entry; put bodies in `findings/log/2026-11.md` and `findings/log/2026-12.md`. Rename the 34 KB `findings/reversing/README.md` to `FUNCTION_INDEX.md` and create a short category README. Move historical `CHANGELOG.md` prose verbatim to `archive/changelog/2026-12.md`; leave active changelog with current release notes and link.

**Gate:** line/claim fingerprint equal before vs union of active+archive after, normalizing only link destinations; status-marker and date counts unchanged; all anchors resolve; `FINDINGS_LOG.md` ≤ 4 KB, reversing README ≤ 4 KB, active `CHANGELOG.md` ≤ 8 KB, each monthly log ≤ 50 KB.

### Phase 3 — Pure moves
One commit per cluster, e.g.:
- `docs: move research reports out of docs`
- `docs: move O4 test plan into findings/o4`
- `docs: relocate raw maskrom analysis under reversing`

For `sparrow2-maskrom-analysis/`, verify `git diff --name-status` shows **R100** for every moved file, no content edits. If the “docs-only” constraint is interpreted as `.md` paths only, skip the directory move and only add an index pointer.

**Gate:** moved files content-identical except link-path updates; clean-clone link checker passes; no code or non-Markdown edits (except allowed pure `R100` rename); ignored `references/` and `analysis/` and untracked `tools/headtrack/` untouched.

### Phase 4 — Merges and archive
Start with `findings/mobile-otg-aoa.md` → `findings/protocol/otg-host-and-field-control.md`; review other same-topic candidates individually. Commit pattern: `docs: merge X into Y`. Append source sections verbatim under a dated source heading; then move source to `archive/...` with the exact superseded line. If two claims conflict, keep both with original dates/scopes; do not resolve or rewrite either.

**Gate:** every source claim line exists in target or archive; marker/date fingerprint unchanged; archive header exact; every archived file listed once in `archive/README.md`; 0 broken links/anchors; only `.md` changes in merge commits.

### Phase 5 — Delete only true stubs and final audit
Expected delete set is empty or tiny. Final audit and per-commit revert test:
```sh
git diff --stat <base>..HEAD
git diff --name-status <base>..HEAD
python3 /tmp/opencode/check_links.py --tracked-only --anchors
python3 /tmp/opencode/verify_claims.py --before /tmp/opencode/claims-before.tsv
```
Scan **added lines only** for disallowed new content: third-party mod-ecosystem names, secret/key material, firmware binaries, legal text.

**Gate:** all success criteria in §6 met; each commit reverts independently in a temp worktree; no untracked/user files modified.

---

## 4. Ten concrete cleanups to do first

| # | Path | Action | Rationale |
|---|---|---|---|
| 1 | `findings/mobile-otg-aoa.md` | Merge verbatim into `findings/protocol/otg-host-and-field-control.md`; archive source with superseded line | Stray, zero inbound links, same Orange Pi 5 / USB field-host subject |
| 2 | `findings/sdr/sparrow2-maskrom-analysis/` | Pure rename to `findings/reversing/raw/g3-maskrom/`; update `sparrow2-maskrom-and-bootrom.md` pointer | Raw Ghidra output under SDR with no inbound links |
| 3 | `findings/README.md` | Slim to category map; move per-category tables into five missing category READMEs | 20 KB competing index duplicates category content |
| 4 | `findings/FINDINGS_LOG.md` | Split 84 KB ledger by month into `findings/log/`; keep short ledger entry | Largest competing register; preserve repeated dates/order |
| 5 | `findings/reversing/README.md` | Rename generated 34 KB matrix to `FUNCTION_INDEX.md`; create short reversing README | Function lookup matrix is not a category index |
| 6 | `CHANGELOG.md` | Archive historical prose verbatim; keep concise active changelog with link | 39 KB active file competes with findings navigation |
| 7 | `docs/` | Add `docs/README.md`; move `g2-analog.md`, `rc-and-motion-usb.md`, `windows-field-notes.md` to `docs/guides/`; move `odji-sensor-api.md` to `docs/reference/` | Makes `docs/` an operator-facing domain with one entry |
| 8 | `docs/elrs-tx-research.md`, `docs/g2-media.md`, `docs/g3-build-support-requirements.md`, `docs/n3-on-device-storage.md`, `docs/n3-recovery-evidence.md` | Move to findings categories; move `docs/evidence/g2-19109.json` with `g2-media.md`; update cross-links | Research evidence sitting beside user guides |
| 9 | `findings/FINDINGS_LOG.md`, `findings/dsp/README.md`, `findings/sdr/third-party-sdr.md` | Replace the 3 links targeting ignored `references/` with literal path text or stable non-repo citation | Three links pass locally but fail in a clean clone |
| 10 | `findings/root-and-security/o4-airunit-attack-plan.md` | Move to `findings/o4/` beside O4 evidence; update indexes/links | O4 material split across categories; category-by-target failure |

**Explicitly do NOT touch**
1. Ignored/untracked local trees: `references/`, `analysis/`, and `tools/headtrack/` — read-only context/user work; never commit, prune, or reorganize.
2. Verified hardware evidence bodies and their markers/dates, including raw data/index artifacts (`findings/dsp/data/`, `findings/reversing/index/*.csv.gz`, `findings/sdr/*.csv`) — move only if required, never edit or delete claims.
3. Source, tests, tooling and build trees (`sdr/`, `mods/`, `tools/`, `apps/`, `contrib/`) and the `docs/odji-sensor-api.md` contract content — no code edits, no renames that alter runtime paths.

---

## 5. Risks, failure modes, and detecting a bad merge

| Risk / failure mode | How to detect |
|---|---|
| Silent claim loss or paraphrasing during merge | `claim_fingerprint.py`: every non-link prose line containing ✅/⚠️/❌, ISO date, hex address/hash, table row, or code block from source must exist verbatim in target or archive after normalizing link destinations. Any missing line fails |
| Status/date collapse (“✅ live” merged with “⚠️ static” into one softer claim) | Compare per-claim marker sequence around the same text; marker counts per source must be ≤ target+archive sum and no line may change status token |
| Broken links after path moves, including anchors | Use tracked-file-only link checker plus heading-anchor check in every commit; never use `os.path.exists` alone |
| Heading renames break external anchors | Preserve existing headings when appending merged sections; if a heading must move, keep its text or record the anchor exception explicitly |
| Scope-confused merge | Manual review of target’s scope sentence; if source and target cover different hardware/date/method, stop and keep separate instead of merging |
| Docs-only violation from raw evidence move | `git diff --name-status` must show only `.md`, or `R100` for non-md renamed files with zero byte edits |
| Bad merge hidden by green link check | Check for **deleted lines** other than blanks, added headings, superseded lines, and changed link paths: `git diff --word-diff=porcelain` review against claim registry |
| Revert dependency between commits | Test `git revert --no-commit <sha>` for each commit on a throwaway branch/worktree; a revert requiring edits outside its own paths indicates coupled commits |
| User work overwritten | Compare pre/post `git status --porcelain --ignored`; ignored/untracked paths must remain byte-identical |
| New summary introduces a claim | Treat newly added index text as navigation only; add-line scan for new technical assertions, third-party ecosystem names, secret material, binaries, and legal text |

---

## 6. Measurable success criteria

- **File counts:** active Markdown (excluding `archive/`, `findings/log/`, raw evidence) **143 → ≤ 148**; total tracked Markdown **≤ 153**; **0 orphan active pages** (currently 34 tracked Markdown files have no inbound link); every findings category has exactly one `README.md`.
- **Index sizes:**
  - `findings/README.md`: 20,387 B → **≤ 6,000 B**
  - `findings/FINDINGS_LOG.md`: 84,163 B → **≤ 4,000 B**
  - `findings/reversing/README.md`: 34,003 B → **≤ 4,000 B** (matrix preserved in `FUNCTION_INDEX.md`)
  - `CHANGELOG.md`: 39,292 B → **≤ 8,000 B**
  - `findings/LEXICON.md`: **≤ 16,000 B**
  - `docs/README.md`: **≤ 2,000 B**
  - each category README: **≤ 12,000 B**
- **Link integrity:** clean-clone check against tracked files: **0 broken relative links** (baseline clean-clone breaks: 3); **0 dangling anchors**; 100% of active pages reachable from `README.md` within 3 link hops; `archive/README.md` covers every archived page.
- **Evidence integrity:** **0 lost marker/date/claim lines**; 100% of archived Markdown files have the exact `Superseded by ... (date)` first line; no code/non-Markdown content edits.
- **Commit hygiene:** one topic cluster per commit, messages matching `docs: merge X into Y` / `docs: move X to Y` / `docs: split X`, every commit independently revertable, and `git status` unchanged for ignored/untracked trees.

---

## Assumptions

- Repository state inspected is `ae14934`; local ignored `references/` and `analysis/` are not intended for commit.
- The 4,857-link figure refers to all local Markdown including those ignored trees; tracked documentation link baseline is 650.
- “Research report” routing follows the primary subject using existing findings categories; no new findings category is introduced without separate approval.
- A pure directory rename of raw Ghidra evidence is acceptable as a docs-structure move; if it is not, keep `findings/sdr/sparrow2-maskrom-analysis/` in place and add only pointer/index fixes.
- Supersession date for this cleanup is `2026-12-16` unless the actual move date differs.
