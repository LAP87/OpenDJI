# N3 Offline Workplan — 2026-12-20

Status: ⚠️ items 1–4 complete for the offline scope; a limited **LIVE read-only capture**
is complete; RC-01 and all other live work are on hold pending a quiet window. TA-internal
semantics and live recovery remain open.

## Scope and evidence boundary

This plan covers the next N3 (ZV300/e3t) investigation steps and references a separately
labelled live capture. Historical evidence concerns the previously tested N3 firmware
`01.00.0900`; it is not a measurement of the current SD-card OS experiment or of any other
firmware. The offline analysis makes no new LIVE claim; current read-only observations are in
the [RC-01 read-only report](n3-rc01-readonly-2026-12-20.md).

Use the evidence labels in [the research guide](../README.md#reading-the-evidence):
**LIVE**, **REPLAY**, **STATIC**, **EXTERNAL**, **HYPOTHESIS**, **DISPROVEN**, and
**SUPERSEDED**. Keep device identifiers, private addresses, raw logs, and vendor binaries
out of repository documents; preserve raw material in the existing evidence archive.

## Hardware authorization and current hold

On 2026-12-20 the operator authorized a limited read-only capture and conditionally RC-01.
The capture found active writers and an unavailable UNRD path; the operator then selected a
quiet-window hold. Until a new explicit instruction:

- Make no further device contact, including adb, SSH-to-device probes, DUSS/TA invokes,
  property changes, reboots, or extraction commands.
- Do not drop USB transport or restart the local adb server.
- Do not interrupt, alter, or clean up the concurrent SD-card OS experiment.
- Work only in this assigned worktree and on already preserved host-side artifacts.
- Do not treat a host-side snapshot or reported build property as proof of current stock
  device state. Record source, build, capture date, hash, and coverage before reuse.
- Unrelated working-tree changes are outside this work item and are not staged.

## Sequential work items

Complete one item before starting the next. A blocked hardware item does not authorize
skipping the freeze or substituting a live probe with a static result.

| Order | Item | Concrete output | Current state |
|---|---|---|---|
| 1 | **Offline artifact and provenance audit** | Inventory preserved N3 artifacts; compare duplicate hashes; identify source/build/date and coverage gaps; produce a sanitized manifest and a list of artifacts that must not be mixed. | **Complete — see [artifact audit](n3-offline-artifact-audit-2026-12-20.md)** |
| 2 | **Static TA and caller analysis** | Using only artifacts cleared by item 1, map the remaining cmd 25 `a/b` semantics, cmd 48 derivation inputs, and archived-binary callers of the signing/key APIs. Label every conclusion STATIC or HYPOTHESIS. | **Complete for offline scope — see [static caller analysis](n3-offline-static-callers-2026-12-20.md). TA-internal `a/b` and derivation semantics remain open.** |
| 3 | **Offline recovery preflight** | Convert the existing recovery gaps into exact test cards: backup verification, inactive-slot restore, slot switch, boot0/boot1 repair, `EXT_CSD[179]`, config restore, and firmware-1000+ transport. Verify manifests and tool behavior offline only. | **Complete for offline scope — see [recovery preflight](n3-offline-recovery-preflight-2026-12-20.md). Live recovery remains untested.** |
| 4 | **Host-side regression and replay tests** | Run parser, analyzer, and recovery-tool tests with synthetic or recorded inputs. Do not execute device probes or claim hardware verification from host tests. | **Complete — final host results are recorded below; no device contact.** |
| 5 | **Hardware handoff review** | Present the completed offline evidence, exact live test cards, hazards, required backups, and rollback criteria for explicit operator approval. | **Complete for the current review — limited read-only capture completed; operator selected a quiet-window hold. See [live capture](n3-rc01-readonly-2026-12-20.md).** |
| 6 | **Live phase, only after handoff** | Execute approved recovery tests first; then provisioned-unit/firmware comparisons, payload-aware read-only DUSS tests, pid logging inspection, and feature POCs. Re-evaluate hazards before every state-changing operation. | **Blocked — RC-01 was not executed; no further device contact until the operator announces a quiet window.** |

## Item 1 acceptance criteria

- Every artifact used by later items has a recorded origin and a SHA-256 digest.
- Duplicate copies are identified by hash rather than by filename.
- The audit distinguishes N3 artifacts from ZV900/G2 or other-device material.
- Missing provenance is reported as unknown; it is not filled in by inference.
- The resulting manifest contains no device serial numbers, private addresses, personal
  paths, raw credentials, or vendor binary contents.

## Item 4 host-test record

The final runs used a clean host environment from the repository root. The DUML suite used
`PYTHONPATH="$PWD/tools/duml"` with `/usr/bin/python3.14`; the other Python suites used
`/usr/bin/python3`. The recovery-tool selftest and its clean-environment invocation are
recorded in the [recovery preflight](n3-offline-recovery-preflight-2026-12-20.md).

| Suite | Final result |
|---|---|
| `mods/tests` | 19 tests passed |
| `mods/host` | 15 tests passed |
| `apps/ant_heatmap` | 14 tests passed |
| `apps/ant_compass` | 11 tests passed |
| `apps/rf_motion` | 7 tests passed |
| `apps/blackbox_viewer` | 5 tests passed |
| `tools/duml/tests` | 41 tests passed; 3 skipped |
| `tools/safe-restore/safe_restore.py selftest` | Synthetic gates G1, G2, G3, G5, G6, G7, G8 and `--complete` passed |

Earlier selftest attempts in the desktop AppImage environment launched AppImageLauncher
instead of Python. Earlier DUML invocations with missing or incorrect `PYTHONPATH` failed
with import errors. Those invocation failures are retained in the external logs and are not
counted as passing tests or as evidence of a code defect. The table above contains only the
final clean-environment runs.

These are host-side regression results only. They do not verify the current N3 state, a
live restore, slot switching, TA behavior, or any radio/feature POC.

## Item 5 operator handoff

The evidence package consists of:

- [Artifact and provenance audit](n3-offline-artifact-audit-2026-12-20.md): source/build
  separation, SHA-256 comparisons, clean-versus-modified image identification, and coverage
  limits.
- [Static caller analysis](n3-offline-static-callers-2026-12-20.md): build-separated static
  callers and wrapper behavior, with runtime reachability and TA internals explicitly open.
- [Recovery preflight](n3-offline-recovery-preflight-2026-12-20.md): local integrity checks,
  synthetic gate results, and RC-01 through RC-08 live test/abort cards.
- [RC-01 read-only report](n3-rc01-readonly-2026-12-20.md): current LIVE observations,
  scoped UNRD negative, and the quiet-window hold.
- The host-test record above and the raw logs preserved in the operator evidence archive.

Before item 6 starts, the operator must:

1. Confirm a quiet window: the concurrent SD-card OS experiment is paused or ended, the N3
   is idle, and no active writers or captures remain.
2. Identify the current firmware, slot, and device state with a new approved read-only
   capture; do not substitute the archived snapshots for that capture.
3. Grant explicit hardware ownership and approve the exact live cards to run. Each write,
   slot, bootloader, configuration, or reboot operation requires separate authorization.
4. Confirm that the required hash-verified rollback images and a working recovery path are
   available before any state-changing operation.

Stop and return to the operator on any abort condition in the RC cards, any hash or slot
mismatch, unexpected current-device state, or loss of the recovery path. No live recovery,
controlled transport loss, DUSS/TA invoke, property change, reboot, write, or feature POC has
been performed. A limited read-only adb capture was performed and is documented separately.

## Handoff criteria

The offline phase is ready for review when items 1–4 have documented results, all new
repository pages are linked from their topic index, `check_docs.py` passes, and the live
phase has a separate approval checklist. Full hardware ownership remains an operator
decision; this plan does not grant it.

## Validation record

Latest repository checks, after staging only the files in this work item:

- `git diff --cached --check` — passed.
- `python3 .github/scripts/check_docs.py` — passed: `Checked 171 Markdown files and the flow snapshot`.
- `python3 .github/scripts/flow_index.py` — passed: snapshot `15a0f611b553`, 50 flows, 176
  records, 30 source files. No indexed source was changed by this work item.

These checks validate repository documentation and indexed-source consistency only; they are
not hardware tests.

## Related evidence

- [RC-01 read-only capture and quiet-window hold](n3-rc01-readonly-2026-12-20.md)
- [Offline artifact and provenance audit](n3-offline-artifact-audit-2026-12-20.md)
- [Offline static caller analysis](n3-offline-static-callers-2026-12-20.md)
- [Offline recovery preflight](n3-offline-recovery-preflight-2026-12-20.md)
- [Operational hazards and recovery gates](n3-operational-hazards.md)
- [Oracle exhaustion campaign](n3-oracle-exhaustion-2026-12-19.md)
- [Next RW goals](n3-next-rw-goals.md)
- [N3 recovery evidence](n3-recovery-evidence.md)
- [ZV900/G2 reconciliation](zv900-goggles2-recon.md)
