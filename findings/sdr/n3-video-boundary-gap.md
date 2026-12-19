# N3-01H · The three fields lost at synthetic DMA window boundaries

**Status:** REPLAY (host and AArch64 QEMU replay of one deterministic fixture;
`bash sdr/test_n3_ap8.sh` and `--n3-boundary`) + STATIC (code paths). No device
was used, no radio was keyed, and no live field count is claimed here.

19 December 2026 · OpenDJI baseline `a66508e` · fixture
`sha256 0cc7f3412b2e1cf2f2443afd504f968d695d05fd584101c40353ce14e0494cd5`
(the hash recorded in [N3-01F/G](n3-bench.md#n3-01fg--offline-integration-16-december-2026),
reproduced byte for byte).

## 1. Answer

The stream that publishes 59 fields when it is fed contiguously publishes 56
when the same bytes are cut into 1.5 MB DMA windows. All three missing fields are
accounted for on one code path, and none of them is lost in reception:

- **Reception is excluded.** Both runs detect the same 60 vertical edges at the
  same 60 sample positions, sample for sample (§3). The windowed run reads all
  15,375,360 bytes of the fixture.
- **Publication is excluded.** In the windowed run `fields=56 published=56
  id_errors=0`: every field the decoder completed reached the canvas with the
  expected sequence number, ID and epoch. A field cannot be lost at the publish
  gate without `fields` exceeding `published`.
- **The loss is the daemon's discontinuity declaration meeting the decoder's
  field gate.** `begin_ap8_window()` (the daemon's "DMA restarted, gap length
  unknown" marker) bumps the push sequence with no samples attached, so
  `fm_cvbs_push_gap()` → `fm_cvbs_gap()` takes its reset branch and restarts the
  line counter at 0. The field that ends at the next V-sync is then only as long
  as the samples left in that window, and the field gate accepts a field only
  when `cur_line > 100`. Nine boundaries fell inside nine fields: six published
  with the top 7–125 rows held, three were rejected at 82, 45 and 9 lines.

So the answer to the backlog's (a)/(b)/(c) question is **(a) and (b) jointly,
(c) excluded**: the DMA window circulation places the boundary, and the
field-accounting/qualification gate turns it into a lost field. Without the
`cur_line > 100` half of the gate the same bytes publish 59 (mutation test, §5).

This is a placement-policy cost, not a demodulation defect. Where a window
boundary *really* removed samples, discarding the truncated field is the
conservative choice; the offline fixture removes nothing, so 56 measures the cost
of the declaration itself. §7 states what can be measured live and what cannot.

## 2. Reproduce

```sh
cd sdr
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c test_fm_cvbs.c -lm -o /tmp/n3-cvbs
/tmp/n3-cvbs --ap8-fixture > /tmp/ntsc.s8     # 15,375,360 B, sha256 above
/tmp/n3-cvbs --n3-boundary                   # per-field attribution, ~2 s, native
bash test_n3_ap8.sh                          # 18 AArch64 QEMU runs, ~40 s
```

`--n3-boundary` synthesizes the same fixture in-process, replays it three ways
(16 KiB contiguous, 1.5 MB blocks contiguous, 1.5 MB blocks with the daemon's
one-sequence-number marker per block) and prints one line per field a boundary
touched. `test_n3_ap8.sh` is the existing 18-run suite; its third column is the
windowed case.

## 3. Measured

The three modes, identical bytes, 60 vertical edges each:

| Mode | Fields | Published | `rejected_short` | `rejected_empty` | Hash of the canvas sequence |
|---|---:|---:|---:|---:|---|
| 16 KiB slices, contiguous | 59 | 59 | 0 | 1 | `3181742927056550983` |
| 1.5 MB blocks, contiguous | 59 | 59 | 0 | 1 | `3181742927056550983` |
| 1.5 MB blocks + unknown gap per block | 56 | 56 | 3 | 1 | `677258092622396724` |

Scalar and `-DODJI_CVBS_NEON -DODJI_CVBS_WORKER` builds report identical counts
and hashes in every mode. All 60 V-sync sample positions are identical between the
first and the third row — 256,467 · 512,723 · … · 15,119,315, with no edge added,
moved or lost — so the window cut changes no reception decision. The hash
difference in the last row is the missing publishes, not a different picture: the
surviving rows decode the same.

Field period 256,256 samples (16.68 ms), measured line 976.11 samples
(`line_avg_x100=97611`). A 1,572,864-sample window therefore holds 6.14 fields,
and the 59-field fixture contains nine internal boundaries. Per-boundary result:

| Field | V-sync edge (sample) | Window starts | Lines to the field end | `lines_last_field` | Rows decoded | Held | Interpolated | Verdict |
|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 8 | 1,794,003 | 1,572,864 | 226.6 | 226 | 223 | 17 | 0 | published |
| 14 | 3,331,539 | 3,145,728 | 190.4 | 190 | 187 | 53 | 0 | published |
| 20 | 4,869,075 | 4,718,592 | 154.2 | 154 | 151 | 89 | 0 | published |
| 26 | 6,406,611 | 6,291,456 | 118.0 | 118 | 115 | 125 | 0 | published |
| 32 | 7,944,147 | 7,864,320 | 81.8 | 82 | 78 | 161 | 0 | **rejected** (`cur_line <= 100`) |
| 38 | 9,481,683 | 9,437,184 | 45.6 | 45 | 42 | 198 | 0 | **rejected** (`cur_line <= 100`) |
| 44 | 11,019,219 | 11,010,048 | 9.4 | 9 | 6 | 234 | 0 | **rejected** (`cur_line <= 100`) |
| 51 | 12,813,011 | 12,582,912 | 235.7 | 236 | 232 | 7 | 0 | published |
| 57 | 14,350,547 | 14,155,776 | 199.5 | 199 | 196 | 44 | 0 | published |

`lines_last_field` is the decoder's own line count at the terminating V-sync. It
matches the geometric distance from the boundary to that V-sync to within one
line in all nine cases, which is what makes the attribution a measurement rather
than a guess. `rows_decoded + held + interpolated + blank = 240` holds for every
field in every mode (blank is 0 here).

Three consequences worth recording:

1. **The rejected fields were not empty.** They had 78, 42 and 6 decoded picture
   rows, so the `rows_last_field` half of the gate never fired; only the line
   count did.
2. **The surviving content is the bottom of the field, correctly placed.**
   `place_staged()` addresses the staged lines backwards from the V-sync that
   ends the field, so rows 0..`held-1` hold the *previous* field and the rest is
   this field's real content. That is why the counted rows equal
   `240 - held` exactly.
3. **The §17.7 forty-row repair does not apply.** The unwritten run always starts
   at row 0, and `interpolate_missing()` refuses a run longer than four rows that
   touches row 0 (it would stretch one edge row over most of a moving field).
   Measured `rows_interpolated = 0` in all nine. Raising the limit to 40 fixed
   mid-field bars; a top-of-field run is a different case.

## 4. Mechanism, in code

| Step | Location | Effect |
|---|---|---|
| 1 | `sdr/s2_sdr_daemon.c:1797` `begin_ap8_window()` → `++g_demod_seq` | declares "DMA restarted, gap length unknown"; no sample count, nothing is actually removed in the offline case |
| 2 | `sdr/s2_sdr_daemon.c:1826` (`receive_ap8`) and `:2980` (live ap8 loop) | called once per AP8 command, i.e. once per 0x180000-byte window |
| 3 | `sdr/fm_cvbs_demod.c:1344` `fm_cvbs_push_gap()` | `seq != last_seq + 1` → `fm_cvbs_gap()` |
| 4 | `sdr/fm_cvbs_demod.c:332` | `missing == 0` → reset branch: `fm_cvbs_reset_line()` |
| 5 | `sdr/fm_cvbs_demod.c:383` `fm_cvbs_reset_line()` | `discard_coverage()`, `line_unplaced = 1`, `cur_line = 0` — the row is dropped, the phase restarts |
| 6 | `sdr/fm_cvbs_demod.c:428` `place_staged()` | at the next V-sync the staged lines are addressed backwards from the edge: real rows, correct places |
| 7 | `sdr/fm_cvbs_demod.c:1173` | `if (d->cur_line > 100 && d->rows_last_field)` — field 32/38/44 fail the first half and never increment `frames_completed` |
| 8 | `sdr/s2_sdr_daemon.c:1752` `consume_ap8()` | publishes on `frames_completed` only, so a field that never qualified is never published and never counted as a loss |

The live ap8 route cannot avoid step 1: it requests `dem_bytes = 0x00180000`
(`s2_sdr_daemon.c:2974`) and the comment there already states that the producer
can silently skip samples inside one command and that a byte count cannot prove
continuity. Declaring the discontinuity is the conservative and correct decision;
the cost is what §3 measures.

## 5. Hypotheses, checked and rejected

| Hypothesis | Verdict | Evidence |
|---|---|---|
| (a) the daemon's publish gate in `consume_ap8()` drops completed fields | **DISPROVEN** | `fields == published` in all 18 emulated runs and both builds; `id_errors=0` means every publish wrote the expected seq, ID and epoch. A gate drop requires `fields > published`. |
| (a′) the daemon's field accounting double-counts or reuses an ID | **DISPROVEN** | 56 consecutive IDs, `vsync=60` in both modes, no `free_wraps`, no `reacquired_levels`, `rejected_vsync=0`. |
| (b) the DMA window/ring boundary physically removed samples | **DISPROVEN for the offline fixture** | `samples=15375360` in every mode; the last byte of the fixture is decoded; the contiguous control over the same bytes reaches 59. |
| (b′) the boundary is harmless and the loss is inside the decoder's arithmetic | **DISPROVEN** | relabelling the same bytes as contiguous (same read size, no marker) publishes 59 with the same hash; only the marker changes the count. |
| (b″) relaxing the gate changes nothing | **DISPROVEN** | mutating `cur_line > 100` → `cur_line > 0` in a scratch copy publishes **59** fields in the windowed mode: the gate alone is the rejection site. |
| (c) something upstream in the receive chain loses vertical syncs | **DISPROVEN** | identical 60 edge positions in both modes (e.g. field 32's edge at sample 7,944,147 in both); identical `hsync` count (15,362); `line_avg_x100` 97612 vs 97611, i.e. a 0.01-sample rounding difference. |
| (c′) the level/AGC trackers re-converge badly after the reset, so the field "looks" lost | **DISPROVEN** | `sync_restarts=0`, `rejected_vsync=0`; the V-sync is detected normally, the field simply has fewer than 100 lines after the reset. |

Mutation notes: the two mutations were applied to a scratch copy under `/tmp` and
are not in the tree. Each turned `--n3-boundary` red with a specific line number,
so the new test is sensitive to both the gate and the marker.

## 6. What this does not explain

- **The §17.3 "dead gaps" on G3** (1.9 s and 4.8 s stretches where the demod
  completes *zero* fields) are a different symptom: the boundary mechanism can
  drop at most one field per command, i.e. ~0.38 per window on average, and it
  never produces a multi-second run of zero fields. Keep that open item separate
  from this one.
- **The live per-window field count.** §17.3 reports "~5–6 fields" published per
  1.5 MB loop. That is consistent with the 5.76/6.14 predicted below but a range
  cannot discriminate it, and the run used the 8 ms `host16` window, not ap8.
- **Whether a live window boundary usually removes samples.** The hook can skip
  without reporting; this analysis only prices the declaration, it does not
  measure a real skip rate.
- **The 16 December wording.** [n3-bench.md](n3-bench.md) says the three fields
  "failed to qualify after a restart". Nothing restarts in the fixture: the
  losses line up with window boundaries 1,572,864 samples apart. The conclusion
  in that section (placement policy, not ID errors) is right; the trigger
  description is not.

## 7. Fix: attribution, not repair

**Landed (`fm_cvbs_demod.{c,h}`, daemon `analog.status`, bench output).** The gate
now counts its own two rejection reasons — `fields_rejected_short`
(`rows_last_field > 0` but `cur_line <= 100`) and `fields_rejected_empty` (no
picture rows) — and both are reported beside the existing counters. The invariant

```
frames_completed + fields_rejected_short + fields_rejected_empty == vsync_count
```

holds in every offline mode (59+0+1 and 56+3+1 against 60) and fails only if
samples were lost without a declaration. That is the cheapest way to keep an
"unknown gap" honest: today a live run cannot tell "the demod stopped producing
fields" from "the gate rejected fields it produced", which is exactly the
question §17.3 left open.

**Not done, and why.** The obvious repairs were considered and rejected on
evidence:

- *Carry the field phase across the boundary* (`fm_cvbs_set_gap(n)` with the real
  gap): needs the missing sample count, which the AP8 route does not have — the
  hook skips silently and the byte count is exact either way. Without that number
  the row prediction is a guess, and the backlog's "require evidence of source
  continuity before carrying phase" applies. **Rejected, not implemented.**
- *Do nothing on a marker with `missing == 0`*: correct for the synthetic
  fixture, wrong for the device, where the same marker is the only signal that a
  real skip might have happened; it would write post-skip lines to predicted rows
  (the roll the convention exists to prevent). **Rejected.**
- *Lower the `cur_line > 100` threshold*: measured in the same harness, the
  windowed count is 59 at `> 4`, 58 at `> 16` and `> 40`, and 56 at `> 82` and
  `> 100` (the contiguous control stays 59 at every threshold). So `> 16` would
  recover the 42-row and 78-row fields and leave only the 9-line, 6-row field
  rejected — which is the honest reading, since a field with 6 decoded rows out
  of 240 is a 97 % stale frame and publishing it is not obviously better than
  holding the previous one. This is a bench decision, and the counters above now
  give it the data. **Not implemented.**

What would make the gate decision measurable is not more code but a discriminator
between "the window cut the field" and "the radio stopped": the rejected-field
counters plus a source-side continuity signal (per-command hook lap/stall
counters) would separate them. The second half does not exist on this route
today.

## 8. Regression test

`sdr/test_fm_cvbs.c --n3-boundary`, wired into `.github/workflows/test.yml`.

It replays the fixture three ways and requires, per field:

- every V-sync's row partition sums to the field height (`decoded + held +
  interpolated + blank = 240`);
- a field with **no** window boundary inside its interval is published with 240
  decoded rows — so a field lost without a declared boundary fails the test;
- a field **with** a boundary has `lines_last_field` equal to the distance from
  that boundary to the V-sync (±2 lines), and is reported as published or
  rejected;
- the aggregate stays 59 / 56 with 3 rejections, and the counter invariant of §7
  holds.

The test is deliberately a pin on the current placement policy, not a target:
changing the policy must change this test's numbers *and* this document, and
neither can drift silently. A lost field with no boundary to explain it — the one
failure mode a byte-count-only intake cannot detect — is what it fails on.

## 9. Bench capture, ⏳ EJ KÖRT (no device, no radio)

Not run here: the lab host did not answer and no device was attached. Exact steps
for the next exclusive bench session:

1. **Live per-window field count.** Route `ap8`, NTSC VTX, `--progressive-ap8`
   (shared memory), VTX on a fixed scene for 120 s, clean staging directory.
   Read `analog.status` at the end and compute
   `ap8_published / ap8_commands`.
   - **Expected if §4 is right:** ≈ 5.76 fields per 1.5 MB window (6.1375
     available, 0.381 rejected per boundary), with
     `frames_completed + fields_rejected_short + fields_rejected_empty ==
     vsync_count` exact.
   - **Expected if the boundary cost nothing:** ≈ 6.14 and
     `fields_rejected_short == 0`. That would put this finding's live half in
     question and should be reported as such.
   - Files: the daemon's `analog.status` dump (text, < 2 KB), one `sdr-view.log`
     from the same run, and `adb shell dumpsys` is not needed.
2. **Same run, discriminator for §6.** Log per command the `frames_completed`
   delta, `fields_rejected_short` delta and the command duration; a multi-second
   stretch with zero frames and zero rejections is a receive-side stall
   (§17.3's open item), not a gate rejection.
3. **Sample-continuity evidence, if anyone wants to carry the phase.** Nothing in
   the current AP8 command reports a hook lap or stall count, so this needs an
   M7-side counter first. Until then the reset branch stays.

## 10. Data that was checked

- `analysis/` does not exist in this checkout; there is no stored replay set
  there.
- `/tmp/opencode/analog_dvr_test.avi` (18 Dec) is a 640×360 MJPEG AVI, 176
  frames. Its 176 packet timestamps are exactly `k/24 s`, assigned by the muxer,
  so it carries no source field timing and cannot be used as cadence evidence.
  `sd_dvr_test.avi` is the same class of artifact.
- No `gate-scan` log was present, so [gate_stats.py](../../tools/gate_stats.py)
  has nothing new to summarise; its selftest still passes.
- The only usable replay data for this question is the deterministic fixture,
  which is exactly what the recorded SHA-256 allows to be regenerated.
