# N3 Operational Hazards & Brick-Risk Evaluation

Status: ⚠️ working document — compiled 2026-12-19 from session observations, static RE and
live results on N3 (ZV300/e3t, fw `01.00.0900`). Tracks R5–R9 landed 2026-12-19 and are merged
below; reports archived at `~/goggles-backup/n3-oracles-20261219/`.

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
| H10 | State-changing DUSS cids: 0x74 (device password), 0x32 (activation incl. `sec_act_reboot`), 0xe0–0xe2 (secure debug), 0xe5 (DJICare incl. `write_whitelist` 0x12) | Device-password store / activation state / debug state / whitelist file mutation | ⚠️ static map in progress (track R8); handler addresses in trackR4 §3 | Per-op reversibility under analysis (track R8) | Never fired blindly; R8 ratings: CRITICAL sub 3 + 0xe2 debug unlock; HIGH 0x32 RPMB-area increment, 0xe5 write_whitelist, sub 6 license delete, 0x74 password ops (trackR8) |
| H11 | Sweep payload semantics | The 0x00–0xFF cmd_id sweep fired a fixed 8-byte payload at every cid — inert only for cid 0x36; other cids interpret the bytes with their own semantics | ✅ caveat documented ([n3-duss-raw-framing.md](n3-duss-raw-framing.md) §6) | n/a | ✅ cleared by track R8 — no state-changing op fired; all write paths gated behind bytes the payload does not select; only cid 0xe1 ran a real handler body (SN read + nonce query, read-only in normal world, LOW risk) |
| H12 | RF transmission | Regulatory exposure; radio state changes (`geo_country_code` flip not performed) | Operator direction 2026-12-19: TX allowed; regulatory responsibility rests with the operator | n/a | No TX performed; `geo_country_code` not flipped |
| H13 | Shared-hardware coordination | Interrupting other agents' captures/sessions on the same device | Rule: AGENTS.md (branches/worktrees — coordinate hardware access separately) | Serialize mutations; coordinate | In effect |
| H14 | dji_sec logging suppression | Serving pid 2750 emits zero log lines since 14:02:36.798 local while still owning the socket and answering probes correctly | ✅ track R9 + RCE inspection 2026-12-19: pid 2750 confirmed sole owner of socket inode 36567 (fd 7), 19 threads all in normal wait states (nanosleep/futex/epoll/skb), no D-state, no crash artifacts; an earlier 'PID gone' reading was wrong — SELinux denies /proc/2750 to the su domain | Do NOT toggle `dji.sec_service` (init SIGKILLs the instance; possible bind failure); response-based verification fully working | Ongoing — cause undetermined, operationally irrelevant |

**Operator statement (2026-12-19):** anti-rollback is not enforced on DJI goggles — firmware
can be freely upgraded and downgraded. Supporting evidence: the config survey found
`zv300.cfg.sig` with `antirollback=0 enforce=0`. This lowers the brick-risk rating of
anti-rollback-specific writes (H2) but does not make RPMB counter writes (H1) or efuse ops
(H8) reversible.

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
  [tools/root/patch_dji_json.py](../../tools/root/patch_dji_json.py) — ⚠️ track R5: no
  automated restore tool, no live restore run; `zv300.cfg.sig` only restorable byte-exact
  (PRAK-signed, cannot re-sign); 2026-12-12 snapshots single-read/possibly inconsistent.
  `/vendor` file-level restore live-proven manually 2026-12-18; inactive-slot `system`/`vendor`
  restore live-verified per earlier record 33d27a2.
- **Boot/slot repair** → track R5: A/B slots + dual eMMC boot partitions confirmed, but slot
  switch, EXT_CSD[179] flip, boot0/boot1 restore and recovery entry are **static-only, never
  live-exercised**; no AP fastboot/BootROM rescue known; LK fallback threshold unreadable
  (encrypted LK). Docs: [bootchain-ab-and-recovery.md](bootchain-ab-and-recovery.md),
  [lk-boot-and-slot-fallback.md](lk-boot-and-slot-fallback.md),
  [update-engine-repair.md](update-engine-repair.md).
- **Full brick** → track R5: true brick edges identified — both boot partitions dead, env
  both-copies-bad, RPMB — **no recovery path exists** for these. Known footholds: USB RCE
  `19/31` (⚠️ closed on fw ≥1000 per track R5 — an fw-1000+ unit has **no proven recovery
  transport** until `odji_patch_bl.c` is live-proven) and the permaroot vectors
  (`~/goggles-backup/n3-oracles-20261219/trackD-permaroot.md`).

## 4. Track results merged (2026-12-19)

Archived at `~/goggles-backup/n3-oracles-20261219/`:
- **R5** `trackR5-recovery.md` — recovery matrix; top gaps: boot-chain lane never live-exercised,
  fw ≥1000 has no proven recovery transport (19/31 RCE closed; `odji_patch_bl.c` unproven),
  config restore manual/untested. Live-verified today: RCE re-entry, perma-root cold-boot
  re-root + kill switch, 26-target backup verify, inactive-slot restores (record 33d27a2).
- **R6** `trackR6-certdispatcher.md` — only 5 non-default selectors (0x00/0x01/0x02/0x10/0x20);
  RSA sign (0x10) layout decoded (cert_id @+6, sign_type @+0xa must be 0, data @+0x18; only
  cert id 1 signable; 259 B success response) — **key finding**: the cert list global @0x6d260
  has no importer in any pulled binary → [INFER] NULL in the cid-0x36 process → selectors
  0x00/01/02/10 likely return 1 B `0xe3` live; RSA sign probably unreachable via this path.
  Harmless B0 reachability probe (sign_type=1, rejected pre-TA) can confirm: `0xe3`=stop,
  `0xc1`=cert list present. **B0 fired 2026-12-19 16:01 local: returned 1 B `0xe3` → cert
  list NULL confirmed live; RSA sign via DUSS cid 0x36 is closed** (evidence:
  `~/goggles-backup/n3-oracles-20261219/duss/round2-20261219/round2-probes.log`).
- **R7** `trackR7-readonly.md` — reply framing = `[0x00 retcode]+data`; cid 0x01 = keyrepo pack
  version via TA cmd 0x41 (4 varying bytes, no state); cid 0x0e always zero; cid 0x51 needs
  payload[0]=0x02 (chip id) or 0x04 (product SN via /proc/cmdline) — identifier-disclosing;
  cid 0x74 subcmd 0 = fixed ack, other subcmds = password ops (do not probe); built-ins:
  0x00 ping = pure echo, 0x8e msg stats RO (needs exactly 14 payload bytes), 0xfa/0x8f/0xaa =
  control (do not probe). Sweep regex truncated replies — fixed format known.
- **R8** `trackR8-statechange.md` — risk ratings merged into H1/H2/H10; retroactive sweep
  assessment: no state-changing op fired (H11 cleared).
- **R9** `trackR9-logging.md` — pid 2750 alive but silent since 14:02:36.798 (in-process stall
  hypothesis; no crash artifacts; socket inode unchanged); toggle not recommended (H14).
