# N3 Evidence & Reproducibility Bench Book — Audit, Claim Matrix & Process Proposals (T24)

**Track:** T24 · **Date:** 2026-12-19 (snapshot 16:37 UTC) · **Worktree:** `research/n3-unexplored` @ `08baaed`
**Device context:** N3 `ZV300`/`e3t`, fw `01.00.0900`, build `29024` (recorded 2026-12-19 sessions; no device access in T24).
**Scope:** Offline audit only. No adb/DUML/DUSS/TEE/device access was used, no shared file was edited and no commit was made. This file is the only artifact written.

**Evidence labels used here** (canonical set from [`findings/README.md`](../README.md#reading-the-evidence)):
**LIVE** = physical measurement (cited from earlier sessions, not re-run here) · **REPLAY** = offline
command/log/hash replay · **STATIC** = document, code or binary reading · **EXTERNAL** = third-party
result · **HYPOTHESIS** = inference not exercised · **DISPROVEN** = failed under stated conditions ·
**SUPERSEDED** = kept as record, replaced by a linked finding. Everything in §3–§4 is a **PROPOSAL**
(non-normative, not implemented here).

**Locations shorthand:** `ARC` = `~/goggles-backup/n3-oracles-20261219/`;
`TMP` = `/tmp/zv900/`; `FWARC` = `~/Projekt/opendji-archive/artifacts/`;
`KIT` = `~/goggles-backup/n3-20261212-full/`. These are host-only, out-of-repo paths.

---

## 1. Audit findings (STATIC / REPLAY)

### 1.1 Snapshot and checks executed in T24 (REPLAY)

| Check | Result |
|---|---|
| `python3 .github/scripts/flow_index.py` | `15a0f611b553 50 flows, 176 records, 30 source files` — rc 0 |
| `python3 .github/scripts/check_docs.py` | `Checked 164 Markdown files and the flow snapshot` — rc 0 (tracked files only) |
| Working tree | 16 untracked `findings/root-and-security/n3-explore-*.md` files at snapshot (siblings in flight; 9,424 lines total); a 17th sibling `n3-explore-tee-clients.md` (492 lines) appeared during write-up and was not audited in detail beyond its header; none were linked from any index |
| `ARC` contents | 197 files, 445,779,467 B (≈426 MiB); **no `MANIFEST`, `SHA256SUMS` or `README`** |
| `TMP` contents | ≈1.9 GiB pulled binaries/asm/scripts, including ephemeral `gpu/`, `pigeon-cp/`, `rc/`, `airunit/` |
| `ARC` duplicates | `device_cert.der` = `live-survey/device_cert.der` (sha256 `dc9590dc…9b5d`, 885 B); `w_c24_p12.log` = `live-survey/w_c24_p12.log` = `oracle-logs/device-full-20261219/w_c24_p12.log` (sha256 `8ea1975b…ae43`); top-level `oracle-logs/*.log` matches the `device-full-20261219/` copies (spot-checked on `w_c24_p12.log`); `evidence-R9/getprop.txt` = `TMP/evidence/getprop.txt` (sha `2482ac9f…fe7`) |
| `device-full-20261219/` | 83 device probe logs (`find … -type f`), plus 10 files in `oracle-logs/` root and a `.tgz` copy |
| Anchor hashes verified | `ta2.ta` `1bc92808…e6c`, `amt_ta.ta` `b60ae340…408`, `dji_sec` `29b9bfdb…cc8`, `libduml_frwk.so` `9196f88c…db5`; `ta2_t4.log` `9e737560…eec1`; `c61c.log` `2dfd427f…a689`, `c61d.log` `d40f2629…f712`; `daemon.log` `6756f670…51e4`; `duss-s4secret-dump-20261219.txt` `e18a5b76…9ab7`; `evidence-R9/getprop.txt` `2482ac9f…fe7`; `device.p12` `c7b0867c…4154` |
| Label usage scan | 56 Markdown files (tracked + untracked T-docs) still use ✅/⚠️/❌; 15 use bracket labels (`[STATIC]` etc.); 4 use bespoke labels (`VERIFIED-LIVE`, `PRESERVED-LIVE`, `INFERENCE`, `GAP / UNTESTED`, `DESIGN`) |
| Host-only path scan | 217 lines in 35 Markdown files reference `~/goggles-backup`, `/tmp/zv900`, `/tmp/opencode`, `/home/…` or out-of-tree archive paths |
| Relative-link pre-check on untracked docs | 0 broken links in 15 of 16 T-docs; **5 broken links** in `n3-explore-tx-emissions.md:34,64,65,66,73` → `findings/sdr/pwr-tables.md`, `sdr/tx_bringup_bench.sh`, `sdr/pwr_tables.py` (exist only on another branch) |

### 1.2 Labeling drift against the repo convention (STATIC)

- `findings/README.md:28-35` defines LIVE/REPLAY/STATIC/EXTERNAL/HYPOTHESIS plus DISPROVEN/SUPERSEDED for **new** results, but `findings/FINDINGS_LOG.md:3` and `findings/root-and-security/README.md` keep ✅/⚠️/❌ as the primary status column, and the log mixes classes per row (e.g. `FINDINGS_LOG.md:11` packs LIVE TA2/AMT/property claims plus a hazard; `:12` mixes LIVE, STATIC and a scoped negative). Compound status rows hide which sub-claim is which class.
- New sibling docs redefine labels locally: `n3-explore-g3-g2-port.md:7-13` (`VERIFIED-LIVE`, `INFERENCE`, `GAP / UNTESTED`), `n3-explore-duss-state-audit.md:11-14` (`preserved-live`, `inference/hypothesis`), `n3-explore-display-dvr.md:9` (`DESIGN`), `n3-explore-permaroot-writepaths.md:23-33` (`PRESERVED-LIVE`). Some are useful distinctions, but they are not mapped to the canonical labels and are not machine-checkable.
- Evidence-class overreach in prose:
  - `FINDINGS_LOG.md:12` calls cmd 48 a “live per-call **derivative** oracle”; the source finding only proves fresh outputs per call and explicitly says the derivation is unproven (`n3-live-oracles-2026-12-19.md:79-84`). Same overclaim in `n3-duss-raw-framing.md:183` (“same derivative-oracle behavior”) and `log/2026-12-19.md:35`. Suggested split: **LIVE** for fresh nonce+value; **HYPOTHESIS** for derivation.
  - `n3-live-oracles-2026-12-19.md:100` says cmd 2 `check_onetime_auth_msg` “distinguishes validation stages”, but only a single zero-filled input was tried (verdict `0xffff0007`); contrast the explicit “stage interpretation is a hypothesis” for cmd 62 (`n3-tee-amt-ta.md:140`).
  - `n3-live-oracles-2026-12-19.md:124,177` call `0xffff0007` “SHORT_BUFFER”/“exact capacity still unsolved”, while `n3-explore-ta-remaining.md:189,210` resolves the wrapper contract to capacity exactly 4 and says `0xffff0007` is not proven to be SHORT_BUFFER. Contradiction not reconciled.
- Mixed static/live section headers: `n3-root-and-persistence.md:3` (“Confirmed live”) includes item 4 on fw-1000 sanitization, which is STATIC (`:7`); `g3-root-and-comparison.md:3` (“Confirmed live”) includes static whitelist / “untested live” claims in item 4 (`:7`); `n3-property-gated-daemons.md:3-8` correctly scopes live vs static, but top-level status is a compound emoji string.
- `n3-operational-hazards.md:13-14` collapses “static RE or session memory” under one ⚠️ symbol; H7 (`:26`) is explicitly session-memory-only with no repo/archive evidence and should be HYPOTHESIS/untracked-lead, not a hazard-register fact.

### 1.3 Stale statuses and superseded contradictions (STATIC)

| ID | Location | Stale / contradictory statement | Current evidence | Suggested fix |
|---|---|---|---|---|
| A1 | `n3-duss-raw-framing.md:183`; `findings/log/2026-12-19.md:47` | “serving PID changed” / “serving PID 2750 gone” | `n3-explore-duss-state-audit.md:43-48`: PID 2750 alive; `/proc/2750` EACCES; logging silenced by DUSS cid `0xfa` (`duss_log_control(0,0,0)`), inode 36567 unchanged | Rewrite to “logging disabled in pid 2750 by cid 0xfa”; mark old wording SUPERSEDED |
| A2 | `n3-live-oracles-2026-12-19.md:124,177`; `log/2026-12-19.md:36` | cmd 94 “exact capacity still unsolved”, SHORT_BUFFER interpretation | `n3-explore-ta-remaining.md:189,210` wrapper contract = 4-byte output; TA return semantics unproven | Correct both docs to capacity 4; remove SHORT_BUFFER label |
| A3 | `n3-tee-amt-ta.md:138-140`; `FINDINGS_LOG.md:11`; `log/2026-12-19.md:11` | cmd 62 padded-to-0xb9 live result `0xffff0007` presented as LIVE | No archived log contains `cmd=0000003e` (grep across `ARC` files and tarballs = 0; only `c61*.log` for cmd 61 exist) | Restore the cmd 62 log to `ARC` with hash, or label “LIVE (recorded) — raw log not archived” and downgrade confidence |
| A4 | `n3-root-and-persistence.md:6` | “cold reboots require a host-side trigger” | Corrected later in same document `:68-73`: all-4-dirs arming re-roots automatically | Remove/replace bullet 3; keep only corrected statement |
| A5 | `zv900-goggles2-recon.md:40-41` | Bench unit identified as “fw Ver.05 = V01.05 = build 10.00.70.96” | Same document `:62-63` shows build `19109`; `n3-explore-g3-g2-port.md:31,129-132` shows build `19109` = `10.00.81.84` = package `01.12`; `STATUS.md` confirms. V01.05 not examined | Change scope to `10.00.81.84`/`01.12` (HYPOTHESIS only for V01.05) |
| A6 | `n3-operational-hazards.md:5,23,29-30,40-45,60-75` | “Updated as track reports land”; R5–R9 listed pending under `/tmp/zv900/…`; H10 “map in progress (track R8)”; H11 “retroactive risk assessment in progress” | R5–R9 are preserved in `ARC/trackR5-recovery.md … trackR9-logging.md`; T05/T03/T06/T05-state-audit supersede the interim R8/R9 conclusions (`n3-explore-duss-state-audit.md:22-48,449-451`) | Mark R-reports landed; point to archive paths; mark H10/H11 updated; move H11 to done |
| A7 | `n3-operational-hazards.md:31` vs `AGENTS.md:18` | H12 says “Operator direction 2026-12-19: TX allowed” while shared AGENTS.md says “Keep RF work receive-only” | Direct policy conflict, also flagged in `n3-explore-tx-emissions.md:15-22,311` | Do not merge TX plans/edits until operator/AGENTS scope conflict is resolved in writing |
| A8 | `findings/root-and-security/README.md:40` | Hazards page “⚠️ working document (tracks R5–R9 pending)” | Same as A6 | Update summary row |
| A9 | `n3-tee-amt-ta.md:85-86` and `:207-219` | “Layouts not yet solved: … 48, 61, 62 …”; §9 asks to solve cmd 61/62, 48, password recovery, TA2 map | Later same-day sections/linked docs resolve cmd 61/62 (`:103-145`), cmd 48 (`n3-live-oracles…:54-87`), TA2 (`n3-tee-fw-verify-ta.md`), cert half of p12 (`n3-live-oracles…:12-52`) | Mark §9 items 1/4/5 partially SUPERSEDED; link corrections |
| A10 | `n3-tee-fw-verify-ta.md:9` vs `/tmp/zv900/dji_sec` hash | Doc says binaries pulled from live and/or archive; hash provenance not recorded per binary | §1.1 verified `TMP` hashes match `ARC`/`FWARC` citations for `dji_sec`/`libduml_frwk`/`libdji_secure`; `libfw_util_ca`/`libamt_util` hashes recorded only here | Add hash table to evidence block |
| A11 | `n3-operational-hazards.md:27` (H8) | “TA cmd 0 `efuse_pro`” cited to session notes + trackB | `trackB-ta-layouts.md:449` maps cmd 0 = `efuse_pro` STATIC; raw live/static log still only in `ARC` report (no binary in repo/archive) | Keep STATIC label; remove “session notes” provenance ambiguity |
| A12 | `findings/dsp/n3-live-verification.md:68-72` vs `n3-explore-dsp-loader.md:15-18,72-74,195-205` | Tracked DSP docs report 64,090 `.cells` for live N3 image | T16: that flat count includes record header + type-2 data; true type-1 code across 7 N3 variants = 352,387 `.cells` (59.5 %) | Reconcile DSP docs in a follow-up docs commit; mark old number superseded |
| A13 | `n3-property-gated-daemons.md:25-27` | “across a 0→1→0 toggle … appearing on 0→1 and disappearing on 1→0” | `ARC/.../daemon.log:23-45` records `setprop dji.sec_service 1` rc=0 and socket `@/duss/mb/0x1c04` appearing; section 8 `:153-155` only says “all stopped”, no post-stop `/proc/net/unix` snapshot | Add restored snapshot or narrow claim to “appears on 0→1; cleanup reported stopped” |
| A14 | `n3-explore-ta-remaining.md:189` vs `n3-live-oracles` | Untracked doc's “prior still-unsolved note is superseded” does not update tracked docs | Same as A2 | Update tracked doc at merge |
| A15 | `docs/guides/rc-and-motion-usb.md:67-74` | Claims goggles can receive band 1 at 1 MHz granularity | `n3-explore-tx-emissions.md:197`: hook `is_valid_n3_5g_nf` rejects band 1; capture tool does not switch frequency | Reword as goal/open lead, not capability |
| A16 | `n3-explore-sdr-bench.md:29,194` citing `field-aligned-capture.md:102-163` | Docs' metadata/flags response is stale vs current code | T14 notes code drift; not corrected in tracked doc | Update/flag field-aligned-capture doc |

### 1.4 Claims without preserved raw evidence, or with only ephemeral dependencies (REPLAY)

Grep across `ARC` (all logs/tarballs) for `cmd=<hex>` and key values established:

1. **AMT cmd 62 padded-0xb9 result (`0xffff0007`) — no raw log.** No archived file or tarball member contains `cmd=0000003e`; cmd 61 logs exist (`c61.log`, `c61b.log` fail; `c61c.log`, `c61d.log` success, byte-identical payload). Claim at `n3-tee-amt-ta.md:138-140`.
2. **2026-12-18 TA live session values — no archived log.** No `ARC` file or `TMP` text log contains the cmd 35 anti-rollback `0xdc610000`, cmd 13/16 derived keys, cmd 5 nonce, or cmd 87 result; `cmd=0000000d/10/23/57` do not appear in any archived log (`n3-tee-amt-ta.md:68-86`). The derived 32-byte keys are printed verbatim in the tracked repo (`:78-79`) with no raw log reference.
3. **TA2 cmd 1 `0xffff3024` observation** cites only an archived verifier transcript under `/tmp/opencode/sub16-vibe-opencode/logs/…` (`n3-explore-ta-remaining.md:25,82`), outside `ARC`.
4. **ION ioctl sweep observation `0xc0184908`** is admitted unarchived in `n3-tee-fw-verify-ta.md:68-71`.
5. **AMT cmd 61 other-size sweep** is admitted unarchived in `n3-tee-amt-ta.md:113`; only 4 `c61*.log` files exist (success at `0x68`, fail for two other attempts), so “all other sizes → BAD_PARAMETERS” is broader than the archived evidence.
6. **GPU p12 search** evidence is `TMP/gpu/gpu_jobs.log` (exists; tail `[-] no match in searched space`, `ALL GPU JOBS DONE`), but it is not copied into `ARC` (`n3-live-oracles…:202`, `n3-explore-fw1300-ufie.md:43`).
7. **DUSS raw `su:s0` sendto EACCES** (`n3-duss-raw-framing.md:91-115`) has no probe output log in `ARC`; only the source (`tools/root/duss_probe.c`, copy in `ARC`) and the static policy argument.
8. **Property toggle stop half** — see A13; `daemon.log` records start/socket appearance, not the disappearance snapshot.
9. **DUSS state audit live snapshot (16:10–16:26)** — `n3-explore-duss-state-audit.md:3,248-265,405-445` cites preserved 15:52 `evidence-R9/` copies and 16:03 `round2-20261219/`; its own 16:10/16:23/16:25 live readings are not stored as raw files in `ARC` (archive tree contains no post-16:03 snapshot of system.log rotations or `/proc/net/unix`).
10. **Sibling live read-only queries** in T02 (`n3-explore-duss-peers.md:5-8,16-18`; binaries copied to `/tmp/t02/livebins/`, not in `ARC`), T05 (`n3-explore-recovery-gaps.md:11-13,81-97`), T07 (`n3-explore-optee-supplicant.md:7`), T09 (`n3-explore-permaroot-writepaths.md:3-9,60-76`) are recorded only in prose; no raw command transcripts are listed in their evidence sections.
11. **Static inputs live outside repo and `ARC`.** Pulled vendor binaries/asm are in `TMP` (ephemeral), firmware trees in `FWARC`, 26-target kit in `KIT` (≈7.65 GiB dir). `ARC` contains reports/logs, not binaries; docs cite `/tmp/zv900/...` or `FWARC/...` directly (e.g., `n3-explore-duss-cert-handlers.md:9-14`, `n3-explore-ota-1000.md:8-10`, `n3-explore-g3-g2-port.md:16-26`).
12. **Raw archive has no manifest or checksums.** Duplicated files and `.tgz` copies were verified equal for key anchors, but 197 files/445 MB carry no recorded byte sizes/SHA-256 or sensitivity marks. The `.tgz` archives duplicate files already on disk (only `duss/pi-duss-probes-followup-20261219.tgz` adds unique probe scripts).

### 1.5 Host-only paths and reproducibility (STATIC)

- 217 lines in 35 Markdown files reference host-only paths. High-impact examples: `n3-tee-amt-ta.md:117,123-132`, `n3-live-oracles-2026-12-19.md:8,31,75,86,139,202`, `n3-duss-raw-framing.md:11,69,123,131,165-174,183`, `n3-config-survey-2026-12-19.md:6-8,19`, `n3-property-gated-daemons.md:27` (hazards), all 16 untracked T-docs.
- `~/goggles-backup/n3-oracles-20261219/` is private and not in the repo; `/tmp/zv900` and `/tmp/opencode` are ephemeral and will disappear; `FWARC`/`KIT` are out-of-tree and large (the 26-target N3 kit alone is 7.65 GiB). Tools are in-repo (`tools/root/tee_probe.c`, `tee_probe2.c`, `duss_probe.c`, `n3_reentry.sh`, `tools/duml/exp_blackbox_rce.py`, `tools/crypto/p12gpu.cpp`), but inputs/fixtures and most raw logs are not. Under CONTRIBUTING's ban on committing vendor binaries, repo-only reproduction of static claims is impossible for most rows; at best the reviewer can verify hashes/commands against `ARC`/`TMP`.
- `ARC` has no hash/provenance manifest (see 1.4.12); docs record hashes inline for some artifacts (`device_cert.der`, `dji_sec`, `libduml_frwk.so`, `ta2.ta`) but not all cited logs.

### 1.6 Metadata gaps (STATIC)

- Good metadata examples: `n3-tee-fw-verify-ta.md:3-13`, `n3-tee-amt-ta.md:3-13`, `n3-live-oracles-2026-12-19.md:3-8`, `n3-config-survey-2026-12-19.md:3-8`, most T-docs (`n3-explore-display-dvr.md:3-6`, `n3-explore-dsp-loader.md:3-5`, etc.).
- Missing/incomplete: `n3-root-and-persistence.md:3` has device/build but no date or method and mixes 0900/1000/1100 in one status; `g3-root-and-comparison.md:3` has no date/method and mixes live + static (and external Windows-host detail); `zv900-goggles2-recon.md:3` has date but version scope is wrong (A5); `n3-permaroot-hunt.md:1` has date in title but live section `§7` lacks firmware/method in header; `n3-duss-raw-framing.md:3` lacks date in status line; `n3-property-gated-daemons.md` §4 G2 rows are static dispatch analysis from the N3 library, not G2-specific images (`:191-193`); `n3-operational-hazards.md` entries mix session memory with static RE without per-row date/device.
- Sibling docs with live queries (T02/T05/T07/T09/state audit) do not record the exact commands/outputs in `ARC` (see 1.4.9–10), even though they name device/firmware/date.

### 1.7 Hygiene, sensitive material and policy conflict (STATIC)

- **Tracked repo already contains material CONTRIBUTING.md:56-59 asks PRs not to contain** (device serials, board/cert identifiers, ADB serials, private LAN IPs, personal paths):
  - Device serial / board id / chip-SN / cert serial in `n3-live-oracles-2026-12-19.md:35,37,118,147-148`, `n3-tee-amt-ta.md:193-194`, `n3-config-survey-2026-12-19.md:88`, `log/2026-12-16-to-18.md:12`, `log/2026-12-19.md:11,34`.
  - **Derived device-specific 32-byte keys printed verbatim** at `n3-tee-amt-ta.md:78-79` (cmd 13 log and cmd 16 ADSB). No raw log for them is archived (1.4.2).
  - ADB serial in `findings/protocol/g3-mb-route-map.md:275`, `findings/protocol/otg-host-and-field-control.md:13,50`, `findings/sdr/sparrow2-g3-live-surface-scan.md:187`; private LAN IP in `findings/protocol/otg-host-and-field-control.md:243`, `tools/opendji-web/README.md:9`.
  - Untracked T-docs add 53 matching lines containing the same serials/board/cert identifiers, LAN IP, ADB serial, `/home/…` and `~/Projekt/…` paths (e.g., `n3-explore-duss-cert-handlers.md:308,371-373,592,637`, `n3-explore-recovery-gaps.md:13,86,383`, `n3-explore-duss-state-audit.md:6,250,403`, `n3-explore-permaroot-writepaths.md:6`, `n3-explore-optee-supplicant.md:7`).
- Raw `ARC` legitimately keeps `device.p12` and raw cert/identity logs (private archive; should stay out of repo). The repo-side problem is duplicating identifiers/keys in Markdown.
- **Rule conflict:** `AGENTS.md:31` says preserve raw evidence and technical identifiers; `CONTRIBUTING.md:56-59` forbids serial numbers, ADB IDs, private LAN IPs, personal paths. Proposed resolution: raw identifiers stay only in the private archive (`ARC` manifest records sensitivity/redaction); repo uses structural identifiers (UUIDs, ioctls, fourccs, symbol/offset names) and redacts device-specific values/keys. Needs an explicit policy note in `findings/README.md` (not edited here).

### 1.8 Docs index and flow-index drift (REPLAY/STATIC)

- **Untracked docs** (16 `n3-explore-*.md` audited, plus the late `n3-explore-tee-clients.md`) are invisible to `check_docs.py` (`git ls-files` source, `.github/scripts/check_docs.py:206`). Once staged without edits they will fail: all are unlinked from `findings/root-and-security/README.md` (topic-index coverage check) and unreachable from root; `n3-explore-tx-emissions.md` has 5 missing relative links (1.1). Also not summarized in `FINDINGS_LOG.md`. The late `n3-explore-tee-clients.md` header carries the same host-path/LAN-IP hygiene issue as the others.
- **Flow index passes mechanically** (`docs/flow-index.json` snapshot `15a0f611b553`, 50 flows, 176 records, 30 sources; `docs/README.md:23` matches) but is curated, not exhaustive: only 1 of 30 sources is in `findings/root-and-security/` (`n3-recovery-evidence.md`, covering records `backup`, `recovery`, `selection`, `remount`). None of the TA/DUSS/property/live-oracle/config/OTA/G3/G2/SDR-security findings are indexed. Its evidence vocabulary (`Code`, `Configuration`, `Host test`, `Device test`, `Documentation`; `.github/scripts/flow_index.py:56`) is a second taxonomy not mapped to the findings labels. No indexed source changed in T24, so there is no mechanical drift; the process gap is that merging new N3 findings leaves the flow index unchanged while `check_docs.py` still passes.
- **Stale topic summaries:** `findings/root-and-security/README.md:40` hazards row says R5–R9 pending (A6/A8); `README.md:34` TA2 row and `:33` AMT row carry compound emoji statuses; `README.md:37` cmd-48 row says “derivative oracle” (1.2); `README.md:38` DUSS row omits the `0xfa` log-control side effect and repeats no PID claim (ok) but should link the state audit.
- **Code/doc drift relevant to bench claims:** `docs/guides/rc-and-motion-usb.md:67-74` claims band-1 capability not implemented (`n3-explore-tx-emissions.md:197`); `field-aligned-capture.md:102-163` metadata/flags response stale vs code (`n3-explore-sdr-bench.md:29,194`); `mods/mods/analog-menu/README.md` vs `mods/manifest.toml:273-287` and `display-compositor-and-ui.md:19,22` stale (`n3-explore-display-dvr.md:44,46,49`).

---

## 2. Claim → evidence → status matrix

**“Repro from repo?” definition:** **Y** = a reviewer with only this git checkout can re-run/verify the claim offline; **Partial** = tool/script/procedure or fixture is in-repo but the required device/binary/log input is only in `ARC`/`TMP`/`FWARC` (methods are reproducible, result is not); **N** = raw evidence or source artifact is not preserved in any archive, or the claim is a one-off live observation. Hardware claims are never Y without the device.

### 2.1 TA trustlets, ION ABI, AMT oracles

| ID | Claim | Evidence class | Where raw evidence lives | Repro from repo? | Gaps | Suggested label |
|---|---|---|---|---|---|---|
| T01 | TA2 (`09db16c0…`) cmd 2 is a live sealed-container verify oracle: genuine `ta2.ta`/`amt_ta.ta` ret=0; payload flip -13; name mismatch -4; bad magic -1; cmd 3 init ret=0 | LIVE | `ARC/oracle-logs/device-full-20261219/ta2_t1..t4,tamper1,badname,badmagic.log` (e.g. `ta2_t4.log` sha `9e737560…eec1`); tool `tools/root/tee_probe2.c`; container hashes in §1.1 | Partial (tool in repo; containers/logs in `ARC`/`TMP`; needs N3) | Per-code meanings are HYPOTHESIS (`n3-tee-fw-verify-ta.md:33-42`); single unit/fw; source citations `:3-13` | **LIVE** (return codes); **HYPOTHESIS** (stage meanings) |
| T02 | Sampled ION buffer regions read back zero after cmd 2 on success and failure; no plaintext observed in sampled regions; “decrypt-in-place” disproven for sampled regions | LIVE (scoped) | `ARC/oracle-logs/device-full-20261219/ta2_t4.log:18-20` (0/192/4096 windows); `ta2_tamper1/badname/badmagic.log` | Partial | Only sampled regions; mechanism unknown; unsampled bytes and wrapper copy-back untested (`n3-tee-fw-verify-ta.md:43-55,126-147,217-223`) | **LIVE** (scoped observation) / **DISPROVEN** (plaintext readable in sampled regions) / **HYPOTHESIS** (mechanism) |
| T03 | Vendor ION ABI: ALLOC `0xc0204900`→u32 handle; SHARE `0xc0084904`→fd; mmap works; REGISTER_FD `0xc018a408` 24-B arg fd-only, positive rc = success, kernel fills size/id | LIVE | `ARC/.../ta2_t4.log:8-17` (`ION_ALLOC`, `ION_SHARE`, `REGISTER_FD rc=5 size=204800 id=3`); tool `tee_probe2.c:192-196` | Partial | `0xc0184908` heap-count query from ioctl sweep not archived (admitted `n3-tee-fw-verify-ta.md:68-71`); TEE-SHM fallback untested (`:200-215`) | **LIVE** (core ABI); **STATIC** (libion context); missing log noted |
| T04 | TA1 cmd 35 reads anti-rollback (`0xdc610000`), cmds 13/16 derive 32-B log/ADSB keys, cmd 87 flyctrl filter returns ret=0 without debug gate, cmd 65/67 no keyrepo pack, cmd 8/15 etc. | LIVE (recorded 2026-12-18) | **No raw log found** in `ARC` or `TMP` text logs (`cmd=0000000d/10/23/57` absent); documented in `n3-tee-amt-ta.md:68-86` and `log/2026-12-16-to-18.md:9-10` | N | Raw session logs missing; derived keys published in repo (`:78-79`, PII/secret); single unit/fw | **LIVE (recorded; raw log missing)** — restore log or downgrade |
| T05 | TA1 cmd 24 `pkcs12_parse` extracts 885-B DER device cert from password-protected `device.p12` with no password parameter | LIVE | `ARC/.../w_c24_p12.log` (sha `8ea1975b…ae43`; raw DER hex) + `ARC/device_cert.der` (sha `dc9590dc…9b5d`, 885 B; duplicates verified) | Partial (`openssl x509` view works on cert; probe tool in repo) | In-TA password source is HYPOTHESIS (`n3-live-oracles…:19-22`); cert identifiers/PII printed in tracked docs (`:35,37`); private key not returned | **LIVE** (certificate oracle); **HYPOTHESIS** (password source) |
| T06 | TA1 cmd 48 `cloud_get_device_secret` returns ret=0 for types 0–4/0xff and fresh 16-B nonce+value per call; not a static dump | LIVE (freshness) | `ARC/.../t_c48_t0.log`, `u_c48_t0b.log`, `t_c48_t1.log`, `u_c48_t2/3/4/ff.log`; `oracle-logs/ta_oracle_batch.log` (20 runs); `oracle-exhaustion-20261219/s20_100.log` (100 runs) | Partial (`tee_probe.c` in repo; pairs in `ARC`; `analyze_oracle.py` in `ARC`) | Derivation from device secret unproven (`n3-live-oracles…:79-87`, `n3-explore-ta-remaining.md§3`); docs overclaim “derivative oracle” (1.2); raw output sensitive in private archive only (ok) | **LIVE** (per-call output); **HYPOTHESIS** (derivative origin) |
| T07 | TA1 cmd 61 (`CBPR` `0x52504243`, out size exactly `0x68`) returns deterministic 104-B clear-request with chip SN + serial + 32-B MAC | LIVE | `ARC/.../c61c.log` sha `2dfd427f…a689`, `c61d.log` sha `d40f2629…f712` (identical payload); `c61.log`/`c61b.log` ret `0xffff0006` | Partial | Size-sweep boundary unarchived (admitted `n3-tee-amt-ta.md:113`); serial in repo docs (`log/2026-12-19.md:11`); raw MAC/serial intentionally only in private archive | **LIVE** (msg generation, size 0x68); **STATIC** (caller contract) |
| T08 | TA1 cmd 62 verifies 0xb9-byte peer response; own 0x68 request → `0xffff0006`; padded 0xb9 → value `0xffff0007` | LIVE claimed | **No archived raw log** (`cmd=0000003e` absent from `ARC` logs and tarballs) | N | Raw log missing; stage interpretation admitted HYPOTHESIS (`n3-tee-amt-ta.md:138-140`); write/verify flow never fired (H1) | **LIVE (recorded; raw log not archived)** — restore log or mark unverified |
| T09 | TA2 cmd 1 `fw_util_load` on `ta2.ta` returned `0xffff3024` (`TEE_ERROR_TARGET_DEAD` external name), buffer untouched, followed by RPC D-state wedge and reboot coincidence (H9) | LIVE/STATIC/HYPOTHESIS | `n3-explore-ta-remaining.md:24-26,80-85`; raw log only `/tmp/opencode/sub16-…` (not in `ARC`) | N | Raw log not archived; cause HYPOTHESIS; hazard H9 documented in `n3-tee-fw-verify-ta.md:228-232`, `n3-operational-hazards.md:28` | **LIVE (recorded; raw missing)** + **HYPOTHESIS** (cause) |
| T10 | State reads/controls: cmd 93/95 zeros, 42 ret=0, 97/115/38 distinct codes, 33 state-gated, 26 non-discriminating; cmds 20/21/22 byte-identical to invalid-id control `0xffff0006` (probably absent) | LIVE | `ARC/.../w_c93_lockstat.log`, `w_c95_license.log`, `w_c42_ssdstatus.log`, `t_c97.log`, `w_c115_pwstate.log`, `w_c38_challenge.log`, `t_c33_t0.log`, `u_c33_t1/2.log`, `v_c26_zeros.log`, `x_c26_certpair.log`, `y_c26_*`, `t_c21.log`, `t_c22.log`, `t_ctrl_ffff.log`, `t_ctrl_14.log` | Partial | Cmd 2 line 100 overclaims “distinguishes validation stages” (1.2); cmd 94 stale (A2); single unit/fw | **LIVE** (reads/controls); **DISPROVEN** scoped (20/21/22 absent on this build) |

### 2.2 Property-gated daemons and DUSS

| ID | Claim | Evidence class | Where raw evidence lives | Repro from repo? | Gaps | Suggested label |
|---|---|---|---|---|---|---|
| P01 | `setprop dji.sec_service 1` from `su` rc=0 starts `dji_sec`; socket `@/duss/mb/0x1c04` appears (matches `upgrade.json` peer) | LIVE | `ARC/oracle-logs/device-full-20261219/daemon.log:23-45` (sha `6756f670…51e4`; baseline props, setprop rc=0, `/proc/net/unix` row) | Partial | Stop half (1→0 disappearance) only “all stopped” text (`daemon.log:153-155`), no socket snapshot (A13); `ps` domain restriction is inference | **LIVE** (0→1 start + socket); **HYPOTHESIS** (ps restriction mechanism) |
| P02 | `ctl.start` returns rc=0 from `su`; service start via `ctl.Start` not independently confirmed | LIVE (rc only) | `daemon.log:49-50` (section 3; output in log) | Partial | Android P `CheckControlMacPerms` uncertainty; no start proof | **LIVE** (rc=0) + **HYPOTHESIS** (start path) |
| P03 | Baseline properties, devmem reads of `0xf0a41000` return Bus error (e3t), I2C adapters present, `/cache/ota.zip` absent, `upgrade.json` present | LIVE | `daemon.log:1-22,132-152` | Partial | Single snapshot; `i2c-7` only later recheck; no writes | **LIVE** (read-only observations) |
| P04 | `libdji_secure.so` exports 555 defined symbols (722 dynsym, 167 imports); `dev_info_enable_uart` product-dispatched `busybox devmem` writes (pigeon/e1e/eagle; e3t no-op); `dev_info_reload_sepolicy` = `setprop selinux.reload_policy 1`; 59 `sec_cmd_*` handlers | STATIC | `TMP/libdji_secure.so` (sha `5fb0a572…d6ca`) + `libdji_secure.asm`/`_syms.txt`; `FWARC/zv300-0900/root`; not in repo/`ARC` | N (hash/offset claims; procedure not self-contained) | G2 rows static from N3 library, not G2 images; no devmem writes issued; source binary absent from repo by policy | **STATIC** (scope: fw 0900, single archive match) |
| D01 | DUSS uses abstract datagram sockets `@/duss/mb/0x<host-id>` and 24-B LE “Logic” header (magic `0xDEAD1221`); protocol/built-in command tables; peer map 0x1c00–0x1c07, 0x1e03, 0x1e07, 0x1d02, 0x500, 0xe03/04/07, 0x1704 | STATIC + LIVE (sockets) | `ARC/trackA-duss-framing.md`; live socket rows `daemon.log:51+`, `ARC/evidence-R9/proc_net_unix*.txt`; binaries `TMP`; tool `tools/root/duss_probe.c` | Partial | Static binary not in repo/`ARC`; peer ownership partly inferred from config/strings | **STATIC** (framing) + **LIVE** (observed endpoints) |
| D02 | Raw DUSS send from `su:s0` → `sendto` EACCES; `dji_services` cannot exec probe on `system_data_file` | LIVE (scoped) + STATIC | No probe output log in `ARC`; policy lines cited `n3-duss-raw-framing.md:105-115`; tool in repo | Partial | Raw EACCES transcript missing; scoped to su:s0, fw 0900 | **DISPROVEN** (scoped: raw su:s0 send path) |
| D03 | Host→`dji_sec` chain live-proven via DUML `00/89` `msg_send` to receiver 0x5D (and 0x1F), `target_machine=0x0`; sync send with async `0x8a` report; default handler reply `e0` | LIVE | `ARC/oracle-logs/device-full-20261219/daemon.log` (DUSS survey); `ARC/duss-cid-sweep.log`; `ARC/duss/sweep3-cid-e6-ff.log`; `ARC/trackA2-duss-shell.md`; scripts in `ARC/duss/pi-duss-*.tgz` | Partial (repo DUML tools; scripts only in `ARC`; needs device) | Raw receiver logs for first delivery not isolated in `ARC`; hazards H5 (`route_control`) documented | **LIVE** (chain) + **STATIC** (no sender validation) |
| D04 | Full `0x00–0xFF` cid sweep: cid `0x36` hits `sec_cmd_comm_event_handler`; subcmd map 3=antirollback_write, 4=network/cert, 5=rpmb_clear, 6=license_auth; selector 0x20 returns fresh 167-B secret response | LIVE + STATIC | `ARC/duss-cid-sweep.log` sha `fd9be4ca…8913`; `ARC/duss/sweep3-cid-e6-ff.log` sha `91cefa40…b8803`; `ARC/evidence-R9/logs/system.log.{1,2}`; `ARC/duss/duss-s4secret-dump-20261219.txt` sha `e18a5b76…9ab7`; `oracle-exhaustion-20261219/s20_*.log`; `ARC/trackR4-djisec-cmdmap.md` | Partial | Sweep logs split (wide stops at 0xe5, follow-up e6–ff) and response hex truncated at first space (`n3-explore-duss-state-audit.md:365-383`); subcmd 3/5/6 not fired | **LIVE** (chain, cid/subcmd map, s4/0x20); **STATIC** (handler maps) |
| D05 | R9 `[SEC comm]` log stoppage caused by sweep hitting cid `0xfa` (`duss_event_log_control`) with payload[1]=0 → process-local log flag 0 in pid 2750; process alive, endpoint inode 36567 answering | LIVE (timing/current state) + STATIC (mechanism) + HYPOTHESIS (no memory read) | `ARC/duss/sweep3-cid-e6-ff.log:1`; `ARC/evidence-R9/logs/system.log.1` (sha `dbe09751…0634`); `ARC/evidence-R9/kmsg2.log:2687-2697`; `ARC/duss/round2-20261219/`; `system.log-20261219` | Partial | No `DAT_001d3668` runtime read; audit's own 16:10–16:25 snapshots not archived; `dji_sec`/`libduml_util` build match inferred (libduml_util not live-hash-checked); split/truncated sweep logs | **LIVE** (timing/state) + **STATIC** (mechanism); supersedes old PID/stall wording |
| D06 | DUSS peer inventory: 11 peer binaries handler tables decoded; 10 built-ins on every client; `dji_glasses` 0x1c00 unmapped; possible multi-hop pivot | STATIC (+ LIVE socket list) | `n3-explore-duss-peers.md:23-62`; live binaries copied to `/tmp/t02/livebins/` (not archived); socket snapshot `ARC/evidence-R9/proc_net_unix*` | N | Live binaries in `/tmp/t02` only; live query output not archived; route-table pivots HYPOTHESIS; many payload layouts open (`:729-749`) | **STATIC** (+ **LIVE** observed socket list) |
| D07 | Event-shell subcommands `dump/ping/log/stat/capture/asym_ping/trans_heartbeat/async_ping/route_control`; several state hazards (invalid free in `log --v1`, `capture --add` bounds, route_control drops USB) | STATIC (+ LIVE preserved hazard from 2026-12-12) | `n3-explore-duss-shell-subcommands.md:28-78,758`; `TMP/libduml_frwk.so`; `libduml_util.so` from `/tmp/opencode/n3-bundle/…` | N | Binary inputs outside repo/`ARC`; no live exercise in T01; hazard evidence in earlier logs | **STATIC** (hazards untested live) |

### 2.3 OTA-1000, recovery, G3/G2

| ID | Claim | Evidence class | Where raw evidence lives | Repro from repo? | Gaps | Suggested label |
|---|---|---|---|---|---|---|
| O01 | Inactive slot_1 = complete staged fw-1000 generation (system hash match, env sha1 match, boot0=OTA bootarea, normal/tos/scp prefixes); 7 `/vendor` files match `za530_lite` variants; boot1 = 0900 LK | REPLAY + STATIC | `KIT` (`env.img`, `system.img`, `boot0/1`, `vendor.img`, `manifest`); `FWARC/fw-1000/ota/*`, `FWARC/zv300-0900/*`; report `n3-explore-ota-1000.md:26,64-87` | N (artifacts out-of-tree; no script in repo for this diff) | `EXT_CSD[179]` selector unreadable from `su`; origin of vendor modification HYPOTHESIS; `KIT` is 2026-12-12 era with mods in `vendor_2` | **REPLAY** + **STATIC** |
| O02 | fw-1000 `dji_blackbox` path whitelist closes `19/31` parse/async/special-store sinks; sys_perf/init/SELinux/keys unchanged; RNDIS IP changes to `192.0.2.2`; rehearsal has no proven rollback → NO-GO | STATIC + REPLAY (+ HYPOTHESIS wire response) | `FWARC/fw-1000/root*`, `FWARC/fw-1000/decomp/*`, `FWARC/zv300-0900/*`, `ARC/trackR5-recovery.md`, `n3-explore-ota-1000.md:26-31,96-120,250-268` | N | Exact `0xd6` wire reply HYPOTHESIS; Assistant downgrade untested; rollback path absent; `n3_explore` runbook is PLAN only | **STATIC** (closure) + **HYPOTHESIS** (wire reply) + **PLAN/NO-GO** |
| O03 | Recovery capability: no complete AP-level recovery demonstrated; `safe_restore.py` G5 never fires live (`androidboot.slot_suffix` parse), G9 misses `/system`/`/vendor`; `n3_rescue.py rearm` writes literal `\;` filenames; slot switch / boot0-1 / env restore untested; die BootROM rescues radio die only | LIVE + REPLAY + STATIC | `n3-explore-recovery-gaps.md:32-34,47-78,119-127,150,183-211,229,272-315`; `ARC/trackR5-recovery.md`; `KIT`; `findings/root-and-security/n3-recovery-evidence.md`; tests in `tools/safe-restore`/`tools/rescue` | Partial (host tests/repros in repo; live kit at `KIT`; boot tests never run) | No AP bootloop recovery; env both-copy repair absent; raw restore/writes untested; report itself says live queries not archived | **LIVE** (read-only baseline) + **REPLAY** (host tests) + **STATIC** (gaps) + **DISPROVEN** (claimed gates) |
| G01 | G3 `fw 1400`/build `32055` session root via DUML `0x1b`/set `0x07` ids `0x60..0x65` → re-enum → `adb root`; G3 shares Sparrow2 die; G3-1400 whitelist closes `19/31`; sys_perf sink still present static | LIVE (recorded) + STATIC | `g3-root-and-comparison.md:3-10,27-61`; `FWARC/fw-1400zv902/*`, `FWARC/g3-1400/*` (live captures), `FWARC/g3-full/fw-1400zv902`; report `n3-explore-g3-g2-port.md:28-30,64-76` | N (out-of-tree artifacts; no G3 logs in `ARC`) | No G3 raw live logs in `n3-oracles`; G3 1600 no archived binaries/rootfs/package; TA containers differ in hash; no G3 TA/00-89/toggle live probes (`g3-g2-port:29,70-72,210-215`) | **LIVE** (G3-1400 root, recorded) + **STATIC** (parity); raw log missing |
| G02 | G2/ZV900 rooted via SSID shell injection on bench unit build `19109`/`10.00.81.84` (package `01.12`); persistence marker `/data/enable_uvc`; SELinux still restrictive; `dev_info_enable_uart` pigeon dispatch static, host no-op; no Pigeon shell | LIVE (recorded) + STATIC | `zv900-goggles2-recon.md:37-75`; `n3-explore-g3-g2-port.md:31,166-178`; `FWARC/g2h`-equivalent `/home/…/.opendji-safe/zv900/g2_ap_*`, `TMP/pigeon-stock`; public 15-package archive `FWARC/firmware-archive/assistant-2026-12-18-g2` | N (out-of-tree; no raw logs in `ARC`) | Version label conflict (A5); V01.05/`10.00.70.96` untested/no tree; OTA persistence EXTERNAL only; Pigeon-side execution unreachable; `/tmp/t02`-style live bins absent | **LIVE** (scope `10.00.81.84`, recorded) + **STATIC**; V01.05 **HYPOTHESIS/unverified** |
| G03 | G3 `1600` (`38460`) exists only as live prose; N3 static attack surface ports widely at G3 `1400` (SELinux byte-identical, Logic/00-89/TA wrappers/sec_comm switch present; whitelist only at 1400; `sys_perf_monitor` 0300+) | STATIC + LIVE (recorded) | `n3-explore-g3-g2-port.md:28-33,41-49,64-86`; `FWARC/g3-matrix`, `FWARC/fw-*zv902` | N | "Function-level matrix not synthesized"; 1600 package absent; per-build G3 delta mostly string-level; no live G3 probes; `dji_blackbox 0029–1300` candidate only | **STATIC** (G3 1400); **GAP/UNTESTED** (G3 1600, older builds) |
| G04 | G2 `dev_info_enable_uart` pigeon branch issues non-production `busybox devmem` writes; host e3t_zv900 branch is no-op; Pigeon shell unreachable from host `su` today | STATIC + LIVE (recorded) | `n3-explore-g3-g2-port.md:33,160-162`; `libdji_secure.so` in `TMP` | N | No devmem write performed; Pigeon service-domain access missing; physical ttyS0 observation absent | **STATIC** + **HYPOTHESIS** (effect) |

### 2.4 SDR headline claims

| ID | Claim | Evidence class | Where raw evidence lives | Repro from repo? | Gaps | Suggested label |
|---|---|---|---|---|---|---|
| S01 | N3 analog cadence: earlier RAM replay avg 59.943 fields/s, missed 212/1799 deadlines; continuous NTSC fixture 59 publications → 56 with unknown-DMA-gap declaration; 0 duplicate field IDs in 18 emulated ARM runs; four simultaneous inputs unconfirmed; no live RF/panel result | REPLAY + STATIC (+ device RAM replay recorded) | `findings/sdr/n3-bench.md:31-51,187,286,300`; `findings/sdr/n3-analog-cadence.md`; repo code `sdr/fm_cvbs_demod.c`, `rx_diversity.c`, `s2_sdr_daemon.c`, `sdr/build.sh`; fixture regenerated via documented command (sha `0cc7f341…`) | Partial (code + commands + measured fixture hash in repo; fixture itself regenerated, stored windows not in repo) | No live RF/display/panel measurement; fixture regeneration host-dependent; "device replay" mixed with offline emulation in FINDINGS_LOG:40-41 | **REPLAY** (offline fixture) / **STATIC**; four-input unconfirmed |
| S02 | Two N3 RXDFE chains dead on 0900: only RXDFE2/3 active; masks 0x01/0x02 return len=0; FCC lists 4 antennas (2T4R); G3 1400 all 4 RXDFE tick; no single-bit enable found; N3 L1C key blocker prevents clamp-site map | LIVE + STATIC + EXTERNAL | `findings/sdr/antenna-paths-and-combos.md:15-22,48-50,251`; `n3-bench.md:124-151`; `n3-explore-sdr-bench.md:34`; external upstream `9874738` four-lane report (EXTERNAL) | N (needs device/L1C plaintext; not in repo) | Raw live logs not in `ARC`; four-lane claim upstream EXTERNAL only; lane order at connector unresolved; N3 `l1c.img` keys fail | **LIVE** (2 active chains) + **STATIC**; 4-lane **EXTERNAL** |
| S03 | M7 D-cache stage 2: ring moved to quiet `0x73340000` default ON; quiet-window probe LIVE on N3 (0 changed bytes vs 9,918,554 control); D-cache default OFF; host model test PASS; N3 packer A/B not run | LIVE + REPLAY + STATIC | `n3-explore-sdr-bench.md:26,46-50`; `findings/sdr/m7-dcache.md`, `sdr/test_m7_cache.c`, `sdr/quiet_window_probe.py`, `s2_ap_hook.c` (repo) | Partial (host test/build in repo; probe result live-only) | N3 gain/corruption/restore check absent; quiet probe does not prove unaddressed (`n3-explore-dsp-loader.md:78,316`) | **LIVE** (probe/stage1) + **REPLAY** (model); stage2 **HYPOTHESIS/untested** |
| S04 | USB pool widen: stock N3 depth≥8 ~30–32.6 MB/s live; G3 1600 widen live 44–59 live/91–94 bare; N3 widen unmeasured; dump-engine cfg analysis shows no decimation field | LIVE + STATIC (+ EXTERNAL upstream) | `n3-explore-sdr-bench.md:27-28,95-112`; `findings/sdr/m7-usb-throughput.md:761-803`, `dump-engine-cfg.md:121-163`, code in repo `sdr/`, `s2_usb3_ctl.c` | Partial | N3 widen not measured; dumpcfg tooling unmerged/has bugs; upstream additions EXTERNAL-only | **LIVE** (stock N3/G3 widen) + **STATIC**; N3 widen **untested** |
| S05 | Clip-diversity synthetic only (NTSC 156→0, PAL 154→0 affected rows), no hardware; field-aligned capture host REPLAY only, live correlation never run; capture stall 106–249 s EXTERNAL only, not reproduced; fast-gain N3 findings-only; Raven N3 port unported | REPLAY + EXTERNAL + STATIC | `n3-explore-sdr-bench.md:29-35,235-300`; repo `sdr/rx_diversity.c`, `fm_sync_detect.c`, `n3-bench.md`, `third-party-sdr.md` | Partial (code/tests in repo; no hardware/bench evidence) | No overload VTX live test; field metadata doc/code drift; no N3 long soak; upstream EXTERNAL claims not locally reproduced | **REPLAY** (synthetic/host) · **EXTERNAL** (stall) · **STATIC** (Raven port) |
| S06 | Analog receive-cycle: G3 1600 cycle ~507 ms za530_pro / ~525 ms wm1695; search-hold 100 % strong on za530_pro; N3 cycle/gaps unmeasured; scheduler P1–P3 no visible gain | LIVE (G3 recorded) + STATIC + EXTERNAL | `findings/sdr/analog-receive-cycle.md:5-19,57-59,100-117,149-163,239-248`; `n3-explore-sdr-bench.md:31,268-281`; external G3 panel pacing reference | Partial | G3 wm1695 hold static not patched; N3 unsupported layout; capture stall external | **LIVE** (G3 measurements recorded) + **STATIC** (N3 open) |

### 2.5 DSP and secondary N3-adjacent claims

| ID | Claim | Evidence class | Where raw evidence lives | Repro from repo? | Gaps | Suggested label |
|---|---|---|---|---|---|---|
| X01 | CEVA-X ISA/tooling decoded; SDK `71dff17` assembles/disassembles 35 examples, simulates 10 scalar examples; 16-bit cells, 16-B line reversal | EXTERNAL + REPLAY | `n3-explore-dsp-loader.md:24-30,72-76`; `findings/dsp/n3-live-verification.md:4-5,86-90`; SDK outside repo (reference-tree licence note `findings/dsp/README.md`) | Partial (repo docs/tooling notes; SDK examples not in repo) | SDK external; device-verified tags are reference-author results (`n3-live-verification.md:81-84`) | **EXTERNAL** (SDK) + **REPLAY** (SDK tests) |
| X02 | N3 `dsp_BLLK` is a typed record container (32-B records, type 1 code/type 2 data); shared external type-1 record `0x73340000` 0x520 B across 7 N3 variants + G3; stock loader routine decoded; address `0x20730000` bad; true unknown `.cells` 352,387 (59.5 %) vs old 64,090 | STATIC + REPLAY | `n3-explore-dsp-loader.md:31-74,173-205,313-318`; decrypted `dsp_bllk.bin` and variants in `FWARC`/out-of-tree; `findings/dsp/n3-live-verification.md:24-72` (old count) | N (firmware plaintext not in repo/`ARC`) | Plaintext artifacts out-of-tree; doc reconciliation pending (A12); 151 `.cells` remain in loader record; G3 1600 plaintext from third-party FreeFPV | **STATIC** + **REPLAY**; old count **SUPERSEDED** |
| X03 | No OpenDJI loader/start path for own DSP code on N3; custom DSP demod unverified; L1C↔DSP IPC only partially mapped; quiet ring overlaps stock loader at `0x73340000` | STATIC + HYPOTHESIS | `n3-explore-dsp-loader.md:57-70,78-85,448-518`; `FINDINGS_LOG.md:39` | N | Needs boot/partition writes (AGENTS §1 forbids); DSP execution unproven; G3 cold-boot sequence untested on N3 | **HYPOTHESIS** (open gap); quiet-ring assumption risk |
| X04 | fw1300 readable/sealed boundary exact (XML+1403 plaintext, 2805 `PRAK`/`UFIE` sealed); all public keys fail; p12 GPU search finished no match in finite spaces (`/tmp/zv900/gpu/gpu_jobs.log`, all jobs done) | STATIC + REPLAY | `n3-explore-fw1300-ufie.md:26-49,208-222`; `FWARC/fw-1300`, `FWARC/firmware-archive/...`, `TMP/gpu/gpu_jobs.log` (not in `ARC`) | N | GPU log outside `ARC`; finite-space negative only; private key recovery conditional HYPOTHESIS; ZV900 RPMB/TEE gate unread | **STATIC** + **REPLAY** (finite negative) |
| X05 | OP-TEE supplicant RPC map (services 0/1/2/6/7/10; 3/4/5/8/9 NOT_SUPPORTED), `/dev/tee0` openable from su, `/dev/teepriv0` failure not attributable to SELinux `su` denial (alternative EBUSY/non-su/VERSION) | LIVE (recorded snapshot) + STATIC + HYPOTHESIS | `n3-explore-optee-supplicant.md:35-59`; `ARC/.../supp.log`, `supp2.log`, `c61.log`; `TMP/tee-supplicant`, `libteec.so` | Partial (binaries in `TMP`; logs in `ARC`) | Cause of supp2 failure HYPOTHESIS; live read-only inventory outputs not archived; vendor backport status unknown | **LIVE** (inventory) + **STATIC** (RPC map) + **HYPOTHESIS** (failure cause) |
| X06 | O4 Air Unit/Pro: offline inventory/identifiers; `za530` OTA package parsed (0400), O4 Pro packages absent from local archive; no air-unit hardware touched | STATIC + EXTERNAL | `n3-explore-o4-airunit.md:3-14,19-100`; `FWARC/fw-0400za530/*`, `FWARC/firmware-archive/MANIFEST.json` | N | Plan/static only; no live air unit; archive tool mislabels `fw-0400za530`; Pro/Lite variants external only | **STATIC** + **EXTERNAL**; hardware untested |

---

## 3. Proposed bench-book mechanism (PROPOSAL — not implemented in T24)

Everything in this section is a design proposal. No shared docs, scripts, manifests or commits were made.

### 3.1 Goals and non-goals

- **Goals:** make each high-impact claim atomic and traceable to (a) a canonical label, (b) a raw-evidence locator + hash in the private archive, (c) an exact in-repo reproducer or an explicit "not reproducible from repo" marker, (d) scope (device/build/date/method) and review date; keep `check_docs.py`/flow-index checks green; stay dependency-free (Python stdlib + Markdown/TSV).
- **Non-goals:** no vendor binaries or firmware in the repo (CONTRIBUTING.md:56-59); no new database/web app; no attempt to make live hardware claims repo-reproducible; no automatic mutation of docs.

### 3.2 Artifacts to add later (small, conventional)

1. Private archive manifest `ARC/MANIFEST.tsv` (+ copy of schema in the repo):
   columns `path, bytes, sha256, captured_at, device, build, method, classification, redaction, notes`.
   `classification` ∈ `public | internal | sensitive`; `redaction` says what was removed from the repo copy (never store raw serials/keys in repo).
2. Tracked claims table `findings/root-and-security/n3-claims.tsv` (TSV is ignored by `check_docs.py`'s Markdown scanner; reference it from a finding page/README so it is discoverable):
   columns `claim_id, claim, label, scope, method, repo_evidence, archive_evidence, repro_cmd, gaps, reviewed_at, review_by, supersedes`.
   - `claim_id`: stable `N3-<AREA>-NN` (e.g., `N3-TA-01`, `N3-DUSS-04`).
   - `label`: exactly one of `LIVE|REPLAY|STATIC|EXTERNAL|HYPOTHESIS|DISPROVEN|SUPERSEDED` (optional parenthetical qualifier in `scope`, not in the label column). Compound pages list multiple rows.
   - `repo_evidence`: `path:line` or `path#anchor` entries; must exist in `git ls-files`.
   - `archive_evidence`: one or more `ARC-relative-path#sha256` entries; may be **empty only if** `gaps` states why raw evidence is missing; then the validator requires the label to be downgraded to `LIVE (recorded; raw missing)`-style prose or marked `HYPOTHESIS`.
   - `repro_cmd`: exact offline command(s) using repo paths only, or `none (hardware only)`.
   - `reviewed_at` / `review_by`: ISO dates (default `review_by = reviewed_at + 90 days`, or earlier on next firmware build).
3. Per-page **Evidence block** (template below) placed right after the page header. Narrative remains free-form; the block is the machine-checkable anchor.
4. Optional future validator `tools/verify_bench_book.py` (see 3.5).

### 3.3 Ready-to-use Markdown template

```markdown
# <Topic> — <N3 ZV300 fw 01.00.0900>

**Status:** <LIVE | REPLAY | STATIC | EXTERNAL | HYPOTHESIS> per claim below (aggregate: <mixed — see Evidence block>).
**Device / build:** <model, fw, build, unit count> · **Date / method:** <YYYY-MM-DD; tool/command class>
**Scope / limits:** <single unit? read-only? sampled regions? finite search?> · **Worktree:** `research/n3-unexplored` @ <commit>

## Evidence block

| Claim ID | Claim | Label | Scope / test conditions | Raw evidence (archive-relative, sha256) | Reproduce (repo-only or `none`) | Review by |
|---|---|---|---|---|---|---|
| N3-<AREA>-01 | <one testable sentence, no interpretation> | LIVE | <N3 fw 0900, 1 unit, 2026-12-19, raw `/dev/tee0` invoke> | `oracle-logs/.../x.log#<12-char-sha256>` | `tools/root/tee_probe...` (hardware) | 2027-03-19 |
| N3-<AREA>-02 | <inference sentence> | HYPOTHESIS | <what would prove it> | `oracle-logs/.../x.log#<sha256>` | `none` | 2027-03-19 |

## Findings

Text may cite `N3-<AREA>-NN` instead of repeating status words. Do not put serials, derived keys, ADB IDs, private LAN IPs or personal paths in the repository; say “serial (redacted; in archive manifest `…`)”.

## Gaps / limitations

- <missing raw log, unsampled region, untested firmware, external-only evidence>

## Corrections / superseded

- <YYYY-MM-DD: claim N3-… corrected/superseded by `path:line`; old wording retained in archive or marked SUPERSEDED inline>
```

### 3.4 Claims TSV example rows (schema demonstration; placeholders for secrets)

```tsv
claim_id	claim	label	scope	method	repo_evidence	archive_evidence	repro_cmd	gaps	reviewed_at	review_by	supersedes
N3-TA-01	TA2 cmd 2 returns distinct verdict codes for sealed-container genuine vs tampered inputs	LIVE	N3 fw 0900, 1 unit, 2026-12-19	raw /dev/tee0 invoke via tee_probe2	n3-tee-fw-verify-ta.md:23-31; tools/root/tee_probe2.c	oracle-logs/device-full-20261219/ta2_t4.log#9e7375600e28	sha256sum <ARC>/oracle-logs/device-full-20261219/ta2_t4.log	single unit/fw; stage meanings HYPOTHESIS	2026-12-19	2027-03-19	
N3-TA-04	pkcs12_parse extracts device certificate without a password parameter	LIVE	N3 fw 0900, 1 unit, 2026-12-19	raw TA invoke; cert via openssl x509	n3-live-oracles-2026-12-19.md:12-52	oracle-logs/device-full-20261219/w_c24_p12.log#8ea1975b4226; live-survey/device_cert.der#dc9590dcd9fa	openssl x509 -inform DER -in <cert> -noout -subject -issuer -dates	password source HYPOTHESIS; cert identifiers redacted in repo	2026-12-19	2027-03-19	
N3-AMT-08	cmd 62 padded-0xb9 response yields value.a=0xffff0007 (raw log pending)	LIVE	raw log not archived — downgrade until restored	raw TA invoke	n3-tee-amt-ta.md:136-141		none	raw log missing from ARC; restore or mark HYPOTHESIS	2026-12-19	2026-12-26	
N3-DUSS-05	R9 logging stoppage explained by cid 0xfa process-local log_control	LIVE	N3 fw 0900 pid 2750, timing correlation + static mechanism	log timing + sweep3 + static RE	n3-explore-duss-state-audit.md:22-48; n3-duss-raw-framing.md:181-187	duss/sweep3-cid-e6-ff.log#91cefa406059; evidence-R9/logs/system.log.1#dbe09751513b	none (hardware only)	no runtime flag read; 16:10-16:25 snapshots not archived	2026-12-19	2027-03-19	PID-gone wording
```

### 3.5 Lightweight validator design (`tools/verify_bench_book.py`, proposed)

Single stdlib Python file (~150–200 lines), no network/device access, two modes:

- **Repo mode (default; safe in CI after `check_docs.py`):** validate tracked `n3-claims.tsv` and Markdown pages:
  1. TSV header exact; unique `claim_id`; `label` in canonical set; ISO dates sane (`reviewed_at <= today`, `review_by > reviewed_at`).
  2. Every `repo_evidence` `path:line` exists in `git ls-files` and line range is valid (reuse `flow_index`-style `subprocess git ls-files`).
  3. Every `archive_evidence` entry has `path#64-hex` form (or is empty with non-empty `gaps`); paths are relative (no leading `/`, `~`, `..`).
  4. Every `archive_path` referenced in repository Markdown under `findings/` via the `ARC` shorthand is either present in `n3-claims.tsv` or flagged; forbid raw `~/`, `/home/`, `/tmp/` host paths in *new/changed* finding pages (warn on legacy lines; allowlist in one file if needed).
  5. Forbid device-specific secrets/identifiers in changed Markdown: regexes for the known device serial/board id, 64-hex keys adjacent to “key”, private IPv4 literals, ADB serial pattern, `/home/<user>` — report file:line only, never print matched secret values; allowlist via `--allowlist` if a public technical identifier (e.g., a UUID) triggers.
  6. `--check-due YYYY-MM-DD` fails if any `review_by` is past due (use a 90-day default cadence; warn on missing `supersedes` link target).
  7. Optional `--require-doc-block`: ensure each listed finding page contains an `## Evidence block` table whose `Claim ID`s appear in the TSV.
- **Archive mode (`--archive-root ARC --verify-hashes`):** additionally verify each referenced `ARC` file's byte size and SHA-256, check `ARC/MANIFEST.tsv` covers every file (report unlisted files), and warn on duplicates. This mode is for the lab host, not CI (archive not in repo).
- **Integration boundary:** `check_docs.py` already enforces Markdown links/headings/catalogs/reachability/retired paths/flow index. Do not overload it. Call `verify_bench_book.py` as a separate CI step after staging (`git add`), or locally per §3.7. It must not require the private archive for normal CI.

### 3.6 Raw-evidence handling and review cadence

- **Capture rule:** run the probe with `tee`/per-test log into `ARC/<topic>/` first; compute size+SHA-256 and append `ARC/MANIFEST.tsv`; only then write the finding. A finding that cannot point to an archived file must say `raw log not archived` in `gaps` and must not be labelled plain `LIVE` in the summary table.
- **Privacy rule:** raw serials, board/cert identifiers, chip SN, keys, MACs, `device.p12` stay in the private archive (`sensitivity: sensitive`); repo pages use redacted placeholders and record only hashes/structural facts. This resolves AGENTS.md:31 vs CONTRIBUTING.md:56-59; propose adding one clarifying sentence to `findings/README.md` (not edited here).
- **No duplication:** keep one canonical copy per raw file (e.g., `oracle-logs/device-full-20261219/`), use symlinks or manifest aliases instead of copies; keep tarballs only when they contain unique scripts (as `pi-duss-probes-followup` does).
- **Stale-review cadence:** every claim has `review_by` (default 90 days, or next firmware build). A quarterly `--check-due` run (or pre-release check) flags expired rows; corrections append a new dated line and set `supersedes` on the replacement row. Superseded *pages* still go through `archive/README.md` per AGENTS.md:41-42 and check_docs.py.
- **Branch hygiene:** new finding pages must be linked from `findings/root-and-security/README.md` and summarized in `FINDINGS_LOG.md` in the same PR; run `flow_index.py --write` only when an indexed source changes (docs/README.md:26-31). Avoid new evidence vocabularies: if a distinction like `PRESERVED-LIVE` or `DESIGN` is needed, map it to a canonical `label` + `scope` text.

### 3.7 Exact commands

Existing repo checks (read-only validate vs write):

```sh
python3 .github/scripts/flow_index.py            # validate; prints snapshot/flows/records/sources
python3 .github/scripts/flow_index.py --write    # only after reviewing changed indexed sources
git add -N <new-pages>                           # stage new pages (check_docs only sees git ls-files)
python3 .github/scripts/check_docs.py
```

Proposed bench-book checks (after adding the files in 3.2/3.5):

```sh
python3 tools/verify_bench_book.py --claims findings/root-and-security/n3-claims.tsv
python3 tools/verify_bench_book.py --claims findings/root-and-security/n3-claims.tsv --check-due 2027-01-01
python3 tools/verify_bench_book.py --claims findings/root-and-security/n3-claims.tsv \
    --archive-root ~/goggles-backup/n3-oracles-20261219 --verify-hashes
```

Anchor-evidence re-checks used in this audit (offline, reproduce with `ARC`):

```sh
sha256sum ARC/device_cert.der ARC/live-survey/w_c24_p12.log ARC/oracle-logs/device-full-20261219/ta2_t4.log
openssl x509 -inform DER -in ARC/device_cert.der -noout -subject -issuer -serial -dates
grep -rho 'cmd=[0-9a-f]\{8\}' ARC --include='*.log' --include='*.txt' | sort | uniq -c
for t in ARC/**/*.tgz; do tar tzf "$t"; done   # check for evidence hidden inside tarballs
```

Example reproducer for a repo-verifiable SDR sub-claim (as documented in `findings/sdr/n3-bench.md:41-48`):

```sh
cd sdr && bash build.sh
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c test_fm_cvbs.c -lm -o /tmp/n3-cvbs
/tmp/n3-cvbs --ap8-fixture > /tmp/ntsc.s8   # fixture hash documented in n3-bench.md:51
./s2_sdr_daemon --bench-ap8 < /tmp/ntsc.s8
```

---

## 4. Prioritized actions before external review / PRs (PROPOSAL)

| Priority | Action | Why it most improves trustworthiness | Acceptance check |
|---|---|---|---|
| **P0-1** | Sanitize secrets/identifiers in tracked + untracked docs: remove raw cmd 13/16 derived keys (`n3-tee-amt-ta.md:78-79`), redact device/board/cert serials, ADB serials, private LAN IPs, personal paths (`~/Projekt`, `/home/…`); keep values in private archive with manifest | Directly violates CONTRIBUTING.md:56-59; publishing device keys/serials is an irreversible disclosure risk | `grep` for identifiers/keys/IPs returns only intentional placeholders; archive manifest marks them `sensitive` |
| **P0-2** | Resolve the AGENTS.md:18 receive-only vs `n3-operational-hazards.md:31` “TX allowed” conflict; keep TX plan/tools out of this branch until resolved | Policy ambiguity blocks safe external review and could invalidate RF claims | Written operator decision reflected consistently in AGENTS/hazards/plan scoping |
| **P0-3** | Fix stale/contradictory findings (A1–A16): PID/log stoppage (A1), cmd 94 (A2), cmd 62 raw-log status (A3), `n3-root-and-persistence` bullet 3 (A4), ZV900 build scope (A5), hazards R5–R9/H10/H11 + README row (A6–A8), `n3-tee-amt-ta` §9/line 85 (A9), DSP 64,090 superseded note (A12), toggle stop snapshot or narrowed wording (A13), guide band-1 overclaim (A15) | Stale contradictions are the fastest way for a reviewer to lose confidence; several are one-line edits with existing sources | Each item has a corrected sentence + link to evidence; no doc still states both old and new result without SUPERSEDED |
| **P0-4** | Restore missing raw logs into `ARC` with hashes (cmd 62, 12-18 TA session, TA2 cmd 1 transcript, ioctl sweep, cmd 61 size sweep, GPU log, DUSS EACCES output, toggle-stop snapshot, state-audit 16:25 captures, T02 live bins/queries, T05/T07/T09 query outputs) or downgrade labels to `LIVE (recorded; raw log missing)` per §1.4 | Makes LIVE claims auditable; currently several headline claims have zero preserved raw evidence | `ARC/MANIFEST.tsv` lists each; grep for `cmd=0000003e` and 12-18 values succeeds, or labels downgraded |
| **P0-5** | Split compound status headers/rows into per-claim labels; downgrade inferences (cmd 48 “derivative”, cmd 2 stage verdict wording, TA2 cmd 2 stage meanings) to HYPOTHESIS; standardize new docs on the canonical label set | Prevents live/static/inference bleed and aligns with findings/README.md | Each page has an Evidence block (or table) with one label per claim; no “derivative oracle” stated as live fact |
| **P0-6** | Before merging the untracked T-docs (16 audited + late `n3-explore-tee-clients.md`): add them to `findings/root-and-security/README.md` and `FINDINGS_LOG.md`, fix `n3-explore-tx-emissions.md:34,64-66,73` broken links, strip PII/paths, run `git add` + `check_docs.py` + `flow_index.py` | `check_docs.py` currently passes only because these files are untracked; staging as-is fails link/topic-index/reachability checks | `python3 .github/scripts/check_docs.py` passes with files staged; topic table lists every new doc |
| **P1-1** | Adopt §3 bench-book artifacts: `ARC/MANIFEST.tsv`, `n3-claims.tsv` (start with the ~25 rows in §2), Evidence-block template on high-impact pages, `tools/verify_bench_book.py` (repo + archive modes) | Converts this one-off audit into a repeatable lightweight gate; fits check_docs without overengineering | Validator passes repo mode in CI; archive mode verified on lab host; template documented in topic README |
| **P1-2** | Archive hygiene: de-duplicate copies, record sizes/SHA-256 for all cited files, note which artifacts live in `TMP`/`FWARC`/`KIT` and are not durable, copy durable logs/scripts out of `/tmp/opencode` and `/tmp/zv900` into `ARC` | Current archive has no manifest; `/tmp` will vanish; reviewers cannot distinguish durable evidence from scratch | `ARC/MANIFEST.tsv` covers 100 % of `ARC`; no doc depends solely on `/tmp` for a core claim without a note |
| **P1-3** | Topic/flow-index maintenance: update `n3-operational-hazards.md` README row, link state audit from hazard H10/H11; document that `docs/flow-index.json` is curated (N3 security findings not indexed) and record the mapping between flow levels and LIVE/REPLAY/STATIC labels; keep `--write` only for changed indexed sources | Removes semantic drift despite a green mechanical check | README row/hazard links updated; flow-index docs explain coverage boundary; validate passes |
| **P1-4** | Fix docs-ahead-of-code drift (`rc-and-motion-usb.md` band 1, field-aligned metadata/flags, analog-menu manifest/README, display-compositor doc) | Prevents guides from contradicting current code/evidence | Drifted statements marked goal/HYPOTHESIS or updated to match code |
| **P2-1** | Add a 90-day review cadence (`--check-due`) and, where cheap, repo-only reproducer scripts/tests for offline claims (e.g., DSP record parser, env parser, OTA hash checks) without committing vendor binaries | Keeps the bench book from rotting; raises the fraction of `Partial` rows to `Y` for static/replay checks | Quarterly due check run; new offline scripts listed in claims table `repro_cmd` |
| **P2-2** | Consider a CONTRIBUTING/README clarification distinguishing “technical identifiers preserved” (UUIDs, ioctls, fourccs, symbol offsets) from device-specific serials/keys/private paths; state raw-evidence handling policy | Resolves the current AGENTS vs CONTRIBUTING tension for future contributors | Policy note linked from findings README and CONTRIBUTING |

**Bottom line:** the N3 evidence base is strong where raw logs and tools exist (TA2 verify/ION, cmd 24/48/61, DUSS chain/sweep/state audit, config survey), but external review should wait on P0-1–P0-6: secret/PII redaction, policy conflict resolution, stale-claim corrections, restoring or downgrading unarchived LIVE claims, per-claim labels, and indexing/validating the 16 untracked T-docs. The bench-book manifest + template + validator in §3 is intentionally small and can be adopted incrementally.
