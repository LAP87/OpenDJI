# N3 Operational Hazards & Brick-Risk Evaluation

Status: ⚠️ working document — compiled 2026-12-19 from session observations, static RE and
live results on N3 (ZV300/e3t, fw `01.00.0900`). Updated as track reports land
(R5 recovery, R6 cert dispatcher, R7 read-only handlers, R8 state-changing map, R9 logging).

**Purpose.** Project rule (AGENTS.md §1): writes to boot images, partitions or `/system` —
and by extension any state-changing operation on this device — require that brick risks are
**fully understood and evaluated beforehand**. This document is that evaluation record for
the N3. Nothing marked *never fired* may be fired until the recovery path in §3 is verified
and the operator has explicitly approved the operation.

Evidence labels: ✅ live-observed · ⚠️ static RE or session memory (provenance noted) ·
❌ scoped negative. "Rule:" and "Operator direction:" mark non-technical constraints.

## 1. Hazard register

| ID | Surface | What can go wrong | Evidence | Recovery path | Status |
|---|---|---|---|---|---|
| H1 | RPMB writes (TA cmd 61/62 chain, DUSS subcmd 5, TA cmd 84 `dji_rpmb_anti_msg`) | Secure counter / anti-rollback state corruption; RPMB is counter memory — bad writes may be irreversible | ✅ chain mapped live ([n3-tee-amt-ta.md](n3-tee-amt-ta.md) §3.3); ⚠️ cmd 84 flagged state-changing in session notes 2026-12-19 | None known — treat as irreversible | Generation ops fired safely (cmd 61 live, deterministic 104 B message); **write/verify flow never fired** |
| H2 | Anti-rollback write (DUSS subcmd 3, `sec_tee_antirollback_write`) | Downgrade-prevention state set wrongly → update-flow brick | ⚠️ static (trackR4 §4.3; handler self-checks `payload[0]==3`) | Unknown | Never fired |
| H3 | License state (DUSS subcmd 6: fetch/enable/delete) | License DB mutation; delete likely irreversible | ⚠️ static (trackR4 §4.3) | Unknown | Never fired |
| H4 | Boot images / partitions / `/system` writes | Bootloop / brick | Rule: AGENTS.md §1; ⚠️ A/B + lk fallback docs ([bootchain-ab-and-recovery.md](bootchain-ab-and-recovery.md), [lk-boot-and-slot-fallback.md](lk-boot-and-slot-fallback.md)) | Slot switch + lk fallback + update-engine-repair — verification in progress (track R5) | No writes performed |
| H5 | USB transport disruption (`route_control`, `00/8f`, `51/05`, `00/89 msg_send` bursts) | adb/RNDIS drops (re-enumeration) | ✅ observed twice ([n3-permaroot-hunt.md](n3-permaroot-hunt.md) §hazard; this session) | RCE re-entry [tools/root/n3_reentry.sh](../../tools/root/n3_reentry.sh) (~15 s, live-verified repeatedly) | Observed incidents, recovered each time |
| H6 | wms factory-test event `0x1b` | Factory-test mode during rescue → unpredictable state | ⚠️ [rescue-matrix.md](rescue-matrix.md) (never fire during rescue) | Per rescue-matrix | Never fired |
| H7 | `setprop dji.system_service 0` | dji_sys (upgrade center) stop → DUSS/upgrade loss | ⚠️ **session memory only — provenance not re-verified** (no repo evidence found 2026-12-19) | Reboot / RCE re-entry (hypothesis, unverified) | Never fired; **needs evaluation before any reliance** |
| H8 | Efuse ops (TA cmd 0 `efuse_pro`) | One-time-programmable fuses — irreversible by construction | ⚠️ session notes 2026-12-19; static map in `~/goggles-backup/n3-oracles-20261219/trackB-ta-layouts.md` | None possible | Never fired |
| H9 | OP-TEE RPC starvation | Invokes needing tee-supplicant block in D-state; starting the supplicant from the RCE domain with pending RPCs coincided with a device reboot | ✅ live ([log](../log/2026-12-19.md), OP-TEE RPC hazard row) | Reboot; avoid malformed invokes; probes backgrounded with timeout+log, `ps` checked after | Observed once (reboot coincidence); mitigations in use |
| H10 | State-changing DUSS cids: 0x74 (device password), 0x32 (activation incl. `sec_act_reboot`), 0xe0–0xe2 (secure debug), 0xe5 (DJICare incl. `write_whitelist` 0x12) | Device-password store / activation state / debug state / whitelist file mutation | ⚠️ static map in progress (track R8); handler addresses in trackR4 §3 | Per-op reversibility under analysis (track R8) | Never fired blindly; see H11 |
| H11 | Sweep payload semantics | The 0x00–0xFF cmd_id sweep fired a fixed 8-byte payload at every cid — inert only for cid 0x36; other cids interpret the bytes with their own semantics | ✅ caveat documented ([n3-duss-raw-framing.md](n3-duss-raw-framing.md) §6) | n/a | Retroactive risk assessment in progress (track R8) |
| H12 | RF transmission | Regulatory exposure; radio state changes (`geo_country_code` flip not performed) | Operator direction 2026-12-19: TX allowed; regulatory responsibility rests with the operator | n/a | No TX performed; `geo_country_code` not flipped |
| H13 | Shared-hardware coordination | Interrupting other agents' captures/sessions on the same device | Rule: AGENTS.md (branches/worktrees — coordinate hardware access separately) | Serialize mutations; coordinate | In effect |

## 2. Standing rules (derived)

1. No state-changing op fires without: a hazard-register entry with a static map of what it
   touches, an identified recovery path, and explicit operator authorization.
2. Read-only ops may run with standard probe hygiene: cert enumeration (selectors
   0x00/0x01/0x02), handler dumps (cid 0x01/0x0e/0x51), device-secret oracle (subcmd 4
   selector 0x20).
3. RSA sign (subcmd 4 selector 0x10) is classified **sensitive until assessed** (track R6):
   private-key operation, state impact unknown.
4. Probe hygiene: background with timeout+log, `ps` check after (H9), serialize device
   access, re-enter via RCE if adb drops (H5).
5. Sweeps only after per-cid payload semantics are assessed (H11).

## 3. Recovery capability summary (verify before any write op)

- **adb/transport loss** → [tools/root/n3_reentry.sh](../../tools/root/n3_reentry.sh)
  (RCE probe → setprop injection → USB config cycle → `adb root`) — ✅ live-verified
  repeatedly 2026-12-19 (~15 s).
- **Config file damage** (`/data`, `/blackbox`) → backup pulls in
  `~/goggles-backup/n3-oracles-20261219/live-survey/` (`ms_setting.json`, `us.db`,
  `us_factory.db`, `us_uav.db`, `nfz.db`, `temp_0000.xml`, `device_cert.der`) plus
  [tools/root/vendor_push.py](../../tools/root/vendor_push.py) and
  [tools/root/patch_dji_json.py](../../tools/root/patch_dji_json.py) — ⚠️ restore path not
  live-tested.
- **Boot/slot repair** → [bootchain-ab-and-recovery.md](bootchain-ab-and-recovery.md),
  [lk-boot-and-slot-fallback.md](lk-boot-and-slot-fallback.md),
  [update-engine-repair.md](update-engine-repair.md) — full capability matrix in progress
  (track R5).
- **Full brick** → last-resort paths under analysis (track R5); the known host-independent
  footholds are the USB RCE `19/31` and the permaroot vectors
  (`~/goggles-backup/n3-oracles-20261219/trackD-permaroot.md`).

## 4. Track reports (delivered 2026-12-19)

- **R5** recovery capability matrix + gap list → [n3-explore-recovery-gaps.md](n3-explore-recovery-gaps.md)
- **R6** cert dispatcher full selector table + RSA-sign layout + probe recipes →
  [n3-explore-duss-cert-handlers.md](n3-explore-duss-cert-handlers.md) §2–§5
- **R7** read-only handler data layouts + dump recipes →
  [n3-explore-duss-cert-handlers.md](n3-explore-duss-cert-handlers.md) §4–§5 and
  [n3-explore-duss-shell-subcommands.md](n3-explore-duss-shell-subcommands.md)
- **R8** state-changing risk map + retroactive sweep assessment →
  [n3-explore-duss-state-audit.md](n3-explore-duss-state-audit.md) §3
- **R9** `[SEC comm]` logging stoppage investigation →
  [n3-explore-duss-state-audit.md](n3-explore-duss-state-audit.md) §4 (root cause: `cid=0xfa` log-control clear)

Remaining live/write items stay behind the hazard gates above; these reports are static/read-only
analysis unless explicitly marked LIVE.
