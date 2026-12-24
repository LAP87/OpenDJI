# Adversarial review — Vibe session `31063fbf-9f7a-0b5d-82b3-6909749ba23e`

**Target:** `research-o4-phy` worktree of OpenDJI, HEAD `5ad1c24` (goal cleared; latest commits
`8c608a4`, `5ad1c24` after the previously reviewed `cb130d4`).
**Date:** 2026-12-19 (updated after Vibe finished its goal). **Reviewer:** independent OpenCode verification pass.

**Method / evidence used**
- Diffed `cb130d4..5ad1c24` and re-read all new/changed pages:
  `n3-live-oracles-2026-12-19.md`, `n3-duss-raw-framing.md`, `n3-config-survey-2026-12-19.md`,
  `tools/root/duss_probe.c`, `findings/FINDINGS_LOG.md`, `findings/log/2026-12-19.md`,
  `findings/root-and-security/README.md`.
- Cross-checked raw evidence on the host/device:
  `~/goggles-backup/n3-oracles-20261219/` (`w_c24_p12.log`, `device_cert.der`,
  `oracle-logs/*`, `duss-cid-sweep.log`, `trackA2-duss-shell.md`), `/tmp/zv900/live-survey/`,
  Vibe session journal/chunks (`duss0089d`/`duss_sweep2`/`duss_probe2` outputs), and the
  current device state over SSH→OPi5→adb.
- Re-verified: `openssl x509` on the extracted DER; config files/SQLite/XML offsets; dynamic
  symbol table of `libdji_secure.so`; compile of `duss_probe.c` and `tee_probe2.c`;
  `check_docs.py`; all previously reported stale/contradictory passages.
- No new device mutations were performed in this update.

**Verdict:** the goal deliverables are substantial and the core new live results are real:
cmd 24 returns a real 885-byte device certificate; cmd 48 is a fresh per-call oracle;
the DUSS `00/89` `msg_send` → `dji_sec` chain was genuinely demonstrated; the config survey
matches the pulled files. However, **all eight findings from the previous review remain open
in the working tree** (the two new commits did not touch those files/sections), and the new
material adds several overclaims, a wrong certificate validity date, incomplete sweep
evidence, internal contradictions, and provenance/sensitivity gaps.

---

## 1. Delta since the previous review (`cb130d4`)

New commits:
- `8c608a4` — `n3-live-oracles-2026-12-19.md`, `n3-duss-raw-framing.md`,
  `n3-config-survey-2026-12-19.md`, `tools/root/duss_probe.c`; index/log updates.
- `5ad1c24` — DUSS §6 live host→`dji_sec` chain, `cmd_id` sweep/dispatcher note, reboot
  negative, index/log updates.

`python3 .github/scripts/check_docs.py` → PASS (162 Markdown files). Worktree is clean except
for this untracked review file. The Vibe goal is cleared (`goal.json` has no active goal;
session metadata end time 2026-12-19T12:43:57Z).

**Status of previous findings:** AR-01 … AR-08 are **OPEN/unchanged** at `5ad1c24`
(see §4 below). The new commits did not address them; e.g. `n3-tee-fw-verify-ta.md` §2/§6,
the "723" counts, `[fbg]` debug prints, the ignored `FLAGS`, stale Pi `ta2_oracle.sh`,
property-page status wording, private LAN IP in `n3_reentry.sh`, and the zeroization/secure-memory
overclaim are all still present exactly as reported.

---

## 2. Independently corroborated (old and new)

These hold against the raw logs/files/transcript:

1. **Cmd 24 (`pkcs12_parse`) certificate extraction** — `w_c24_p12.log` shows `nparams=2 cmd=0x18`,
   `ret=0`, 2479-byte input and an 885-byte DER certificate at the output offset; `device_cert.der`
   parses with `openssl x509`: subject `C=CN, ST=GuangDong, L=ShenZhen, O=zv300,
   CN=8EJXMBD0A108SP, DC=8HAXMBF00136JX`, issuer `CN=WM CA, O=DJI WM, ...`, serial
   `D59ACFB11B2CEF21CDCC57205C63A107`, RSA-2048, 885 bytes. Private key not present in the output.
2. **Cmd 48** — `t_c48_t0.log`, `u_c48_t0b.log`, `t_c48_t1.log` show `ret=0`, fresh 16-byte
   nonce/value pairs; the values in the doc for type 0 (runs 1/2) and type 1 match verbatim.
3. **State reads** — `w_c93_lockstat.log` (ret=0, 64 zero bytes), `w_c95_license.log`
   (ret=0, 256 zero bytes), `w_c42_ssdstatus.log` (ret=0), `x_c2_zeros.log`
   (`param1 value.a=ffff0007`), `x_c26_certpair.log` (`value.a=1`) match the doc.
4. **DUSS host→`dji_sec` chain** — session transcript confirms:
   `msg_send target_machine=0x0 host_id=0x1c04 cmd_id=0x1c4` → async `0x8a` report
   `peer_host 0x1c04, resp_len 1, resp_data: e0`, `failed count: 0/1`; `target_machine=0x900`
   produced `-1007`; `system.log` shows `[SEC comm] subcmd(0x00) received` → `result 0xc0`;
   `duss-cid-sweep.log` matches the listed non-default responses up to `cid=0xe5`
   (but see AR-12 for the incomplete range).
5. **Config survey** — verified against `/tmp/zv900/live-survey/`: `ms_setting.json` fields match;
   `us.db` `geo_country_code=28`, `us_factory.db` `=2`, `us_uav.db` `uav_current_product_type=140`;
   `zv300.cfg.sig` is 3360 B with `IM*H`, `PRAK` at 0x28, `CNFG` at 0x60, and plaintext XML
   identical to `temp_0000.xml` at offset 0x260; SDRS pm files are 178/26/18 B with magic `0xabcd1234`.
6. **Device state at review time (13:46 local)** — N3 is back in stock USB composition
   (`2ca3:0020`, `adb devices` empty) after the final reboot test; no `dji.sec_service`/socket
   left on (earlier verified 0/absent). `p12bf` is still running on the host: 9 workers at
   ~90 % CPU each (`./p12bf ex device_p12.cfg abcdefghijklmnopqrstuvwxyz 1 7 ...`, ~9 min elapsed).

---

## 3. New adversarial findings (post-goal)

### AR-09 [HIGH] "The p12 password does not exist in the normal world" is not proven
`n3-live-oracles-2026-12-19.md:129–138` and `findings/log/2026-12-19.md:38` conclude that the p12
password "does not exist in the normal world" after 2,028 identity candidates, 40.7M mutations,
111M PINs and 1.09B `[A-Za-z0-9?!]` len≤5 candidates. That is a finite negative search, not
proof of nonexistence; the document itself says a larger exhaustive search was still running at
doc time, and **9 `p12bf` workers are still running now** (~9 min elapsed at review time). The
password may be longer, outside the charset, or otherwise not in the tested candidate space.
Related wording to soften/label as hypotheses:
- "TA parses the p12 using key material inside the TA" (§1 line 18) — the TA clearly returns the
  certificate without exposing a password, but whether it uses embedded key material, a
  hard-coded password, or an unusual parse path is not established.
- p12 "provenance = OpenSSL-based factory script" (§7 line 136–137) — matching an OpenSSL
  output format is compatibility evidence, not provenance proof.
- "If the password is ever cracked, the 3DES key bag yields the private key offline" — plausible
  but untested.

**Fix:** say "not found in the tested candidate space; brute-force continues", and label the
TA-key-material / provenance / 3DES-chain statements as inferences.

### AR-10 [MEDIUM] Raw-evidence provenance claims are incomplete
- `n3-live-oracles-2026-12-19.md:7–8` states every result below was executed on hardware and
  "Raw logs preserved at `~/goggles-backup/n3-oracles-20261219/oracle-logs/`". That directory
  contains only 9 files: `t_c48_t0.log`, `t_c48_t1.log`, `u_c48_t0b.log`, `w_c24_p12.log`,
  `w_c42_ssdstatus.log`, `w_c93_lockstat.log`, `w_c95_license.log`, `x_c26_certpair.log`,
  `x_c2_zeros.log`. Missing: cmd 48 types 2/3/4/0xff; cmds 33, 97, 115, 38; controls 20/21/22;
  cmds 11/54/63/34/25/9/94; cmd 26 zero-input variants; the `0xffff` invalid-id control.
- `n3-config-survey-2026-12-19.md:5–6` says raw pulls are preserved at
  `~/goggles-backup/n3-oracles-20261219/` **and** `/tmp/zv900/live-survey/`; the backup
  directory contains no `live-survey` files, only `/tmp/zv900/live-survey/` has them.
- DUSS §6 cites a `system.log` excerpt (`[SEC comm] ...`) and the async `0x8a` report text, but
  neither the `system.log` excerpt nor the raw Duml frames are in the backup directory; only
  the 673-byte `duss-cid-sweep.log` and `trackA2-duss-shell.md` are preserved there.
- Several new docs use personal/out-of-tree paths (`~/goggles-backup/...`), so the evidence is
  not reproducible from the repo alone (the repo already references `~/goggles-backup`, but
  new results should have their exact raw logs preserved where cited, or the claim narrowed).

**Fix:** preserve the missing logs (or explicitly say only a subset is archived), fix the
config-survey path claim, and archive the `system.log` excerpt/0x8a frames used for the DUSS proof.

### AR-11 [MEDIUM] DUSS doc still contradicts itself; `duss_probe.c` example is wrong
- `n3-duss-raw-framing.md:3–4` status still ends "next path identified (DUML `00/89` event shell
  in `dji_sys`)" and lines 114–118 still say "**Next path (identified, not yet executed)**" and
  "Payload layout RE ... is in progress" — directly contradicted by §6 ("LIVE ... proven",
  same day) appended by `5ad1c24`. Update the status line and §5 to point to §6.
- `tools/root/duss_probe.c:24–27` documents `duss_probe 1c04 9999 0 20 0600040000000000` as
  "(sec_comm subcmd 6 network, inner len 4)". The same author's live sweep/`system.log` proof
  shows the sec_comm dispatcher is **`cid=0x36`**, not `0x20` (`0x20` is absent from the
  non-default handler list, i.e. baseline/default). Fix the example to `cid=0x36` and note the
  `su:s0` EACCES limitation in the usage text.
- (Tool otherwise compiles cleanly with `-Wall -Wextra`, no warnings.)

### AR-12 [MEDIUM] "cmd_id sweep 0x00–0xFF" overstates what was actually run
`n3-duss-raw-framing.md:154`, `FINDINGS_LOG.md:12`, `findings/log/2026-12-19.md:39` and the
`5ad1c24` commit message all claim a `0x00–0xFF` sweep. The saved `duss-cid-sweep.log` is
19 lines / 673 bytes with **no `SWEEP2 DONE` terminator** (the script only prints that at the
end of `for cid in range(0x00,0x100)`), and the session transcript shows the sweep process was
killed while its tail was still at `cid=e5` (`pkill -f duss_sweep2`; `tail` ends `cid=e5`).
So `0xe6–0xff` were not tested. Either rerun to completion or change the claim to the actual
range (`~0x00–0xe5`, partial) and note the missing terminator in the preserved log.

### AR-13 [LOW–MEDIUM] Certificate validity date is wrong
`n3-live-oracles-2026-12-19.md` §1 table says `Validity | 2024-12-13 → 2074-11-06 (50 years)`.
`openssl x509` on the extracted DER (and the raw DER bytes `19241213080653Z`) show
**notBefore = Dec 13 08:06:53 1924 GMT**, so the actual validity is **1924-12-13 → 2074-11-06**
(150 years). Fix the table (the DER is authoritative; likely a typo in the doc).

### AR-14 [LOW–MEDIUM] Sensitive-material handling contradicts itself
`n3-live-oracles-2026-12-19.md:57–71` prints seven live 16-byte `nonce`/`secret` pairs from
cmd 48 while line 71 says "Sensitive: treat as device-specific oracle output"; the page also
prints board ID/serial/cert details. The repo already contains the unit serial elsewhere, but
publishing exact fresh oracle output pairs is new device-bound material and undermines the
"sensitive" warning. Redact the values (keep structure/lengths) or move raw pairs to the
non-committed evidence directory. The same concern applies to the deterministic, replayable
104-byte clear-request MAC in `n3-tee-amt-ta.md` §3.3 (prior AR-07).

### AR-15 [LOW] "Controls prove 20/21/22 non-existent" overstates the evidence
`8c608a4` commit message says "controls prove 20/21/22 non-existent"; `FINDINGS_LOG.md:12` says
"identical to invalid-id control (non-existent)". The finding page itself (`n3-live-oracles:
90–93`) correctly says "almost certainly **do not exist** (or are unreachable)" and notes
`0xffff0006` is the generic wrong-layout/unknown-command answer. An identical error code plus
no static wrapper supports "likely absent/unreachable", not proof. Align the commit/index wording.

### AR-16 [LOW] Stale `persist.sys.usb.config` status in the same log file
`findings/log/2026-12-19.md:37` still says "`persist.sys.usb.config` settable from `dji_services`
(vector 3, **2 live checks pending**)", while line 39 of the same file (and
`n3-duss-raw-framing.md:175`) reports the reboot test: the property is already `adb` on the unit
and does **not** bring up `adbd` at boot. Reconcile line 37/FINDINGS_LOG with the live negative.

### AR-17 [LOW] Config survey: unsourced RF-selector attribution
`n3-config-survey-2026-12-19.md:50` calls `geo_country_code` "**the RF-regulation selector**".
The values (28 runtime vs 2 factory) are real, but the doc gives no source/test proving this
field controls RF regulation on this firmware; mark it as an inference/standard DJI field or
cite the basis. (The doc correctly says it was not flipped — keep that.)

### AR-18 [LOW] `n3-duss-raw-framing.md` / index minor inaccuracies
- §6 says the shell reply payload begins `\x00\x00msg send uses host:0x... start!`; session
  output shows this text as the DUML reply for receivers `0x5d`/`0x1f`, consistent.
- §6 claims "No sender validation" — static RE claim; fine, but keep it labelled as static
  (the live proof is delivery, not a test of hostile sender spoofing).
- The status line still labels the file "Raw Message-Bus Framing — Reversed Offline, Send Path
  SELinux-Blocked Live" even though the host→dji_sec chain is now live-proven; consider retitling.

---

## 4. Still-open findings from the previous review (`cb130d4`)

These were not fixed by `8c608a4`/`5ad1c24` and remain as written in the previous review:

- **AR-01 [HIGH]** `n3-tee-fw-verify-ta.md` self-contradictions: line 92 still `CBRR /
  0x52524243`; §6 lines 156–163 still `0xc0204901` / `ENOTTY` / fd@24 / flags 1/3; §3 lines
  109–117 still copy-back-on-ret==0 / "buffer unchanged"; old same-day rows in
  `FINDINGS_LOG.md:18–19` and `findings/log/2026-12-19.md:20–26` still carry the old values
  and "live pending" without superseded markers.
- **AR-02 [HIGH]** Zeroization/secure-memory claim is overinterpreted (failure logs
  `ta2_tamper1/badname/badmagic` also show zeroed sampled bytes; only sampled regions were
  checked; "decrypt lands in secure memory" is unsupported). Also still repeated in
  `FINDINGS_LOG.md:11` and `findings/log/2026-12-19.md:9`.
- **AR-03 [MEDIUM]** Error-code/stage interpretations ("integrity enforced", cmd 62
  "MAC-stage failure") are hypotheses, not proven; the "0x20–0x1000 swept" claim lacks a
  saved artifact.
- **AR-04 [MEDIUM]** `libdji_secure.so` still described as "723 exported symbols" in
  `n3-property-gated-daemons.md:99`, `findings/root-and-security/README.md:35`,
  `FINDINGS_LOG.md:19`, `findings/log/2026-12-19.md:25`. Actual: 555 defined exported
  symbols (540 FUNC + 15 OBJECT), 722 dynsym entries incl. 167 undefined imports.
- **AR-05 [MEDIUM]** `tools/root/tee_probe2.c` still has `[fbg]` debug output (lines
  259–264/503–513), stale header comment `s32 fd(out)` (line 24), ignored `FLAGS`/`rflags`,
  `-Wall` warnings, and an untested TEE-SHM fallback presented as live-verified. Staged
  `/tmp/duml_tool/ta2_oracle.sh` still has the old `CBRR`/`m6:0:100` values.
- **AR-06 [MEDIUM]** `n3-property-gated-daemons.md` status line overstates live verification;
  stale "read-only survey planned" (§4 line 143); `ctl.start` wording inconsistent; DUSS
  transport wording (§0 vs §2) not reconciled; `ps` domain-restriction proof is indirect.
- **AR-07 [Low–MEDIUM]** Repo hygiene: `tools/root/n3_reentry.sh:7–8` hardcodes private LAN
  IP `192.168.50.58`; full replayable MAC-bearing clear-request + serial in
  `n3-tee-amt-ta.md` §3.3 (see AR-14 above for new sensitive outputs).
- **AR-08 [LOW]** I2C list in `n3-property-gated-daemons.md` §0 omits `i2c-7` observed in
  live recheck; intermediate `ta2_t3.log` pre-fix run not explained.

---

## 5. Priority fix list (updated)

1. **Correct AR-09/AR-12/AR-13 immediately:** replace the p12 "does not exist in normal world"
   conclusion with a scoped negative; fix the certificate validity to 1924→2074; qualify the
   `cmd_id` sweep as partial (or complete it) and fix the DUSS status/§5 contradictions.
2. **Fix the previous high-severity items (AR-01/AR-02):** stale ION/fourcc/zeroization
   sections in `n3-tee-fw-verify-ta.md`, same-day log/FINDINGS rows, and the unsupported
   "decrypt lands in secure memory" wording.
3. **Provenance & sensitivity (AR-10/AR-14):** preserve the missing raw logs cited by the new
   oracle page, fix the config-survey backup path, archive `system.log`/`0x8a` evidence for
   the DUSS chain, and redact or de-commit the exact cmd 48 nonce/secret pairs.
4. **Clean consistency:** fix `duss_probe.c` example (`cid=0x36`, su EACCES note); align
   "almost certainly non-existent" wording in commit/index; reconcile `persist.sys.usb.config`
   line 37 with the live negative; fix "723" symbol count; clean `tee_probe2.c` warnings/debug/
   fallback; update/delete stale `ta2_oracle.sh`; narrow property-page status; remove private IP.
5. **Operational:** 9 `p12bf` CPU workers are still running (~90 % each) after the goal was
   marked complete; decide whether to stop them and record the outcome. Device was left in
   stock USB (no adb) at review time; confirm that is intended.

All repo/device state checked was left untouched: no new device mutations in this update;
the worktree is clean except for this untracked review file.
