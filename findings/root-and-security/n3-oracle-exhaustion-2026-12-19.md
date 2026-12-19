# N3 Oracle Exhaustion Campaign — 2026-12-19

Status: ✅ complete for this unit/state — every oracle surface driven to its limit on N3
(ZV300/e3t, fw `01.00.0900`, adb root `u:r:su:s0`, 2026-12-19). All raw logs, scripts and
analysis code preserved at `~/goggles-backup/n3-oracles-20261219/oracle-exhaustion-20261219/`
and `.../duss/round2-20261219/`.

Method: live probes via `tools/root/tee_probe` (raw `/dev/tee0` invokes) and the DUSS
`00/89 msg_send` path (receiver 0x5D → host 0x1c04), plus offline analysis (host python:
hashlib/hmac/statistics) and static RE (trackR4/R6/R7 reports, Pi objdump of
`libamt_util.so`). All probe batches run with timeout+log; `ps` checked after (no D-state).

## 1. Derivative oracle — cmd 48 `cloud_get_device_secret` / DUSS subcmd 4 selector 0x20

**152 (nonce, value) pairs collected**: 124 via DUSS selector 0x20 (types 0,1,2,3,4,0xff ×
runs + 100× type 0), 18 via TA cmd 48 (types 0–4,0xff × 3), 10 timed TA pairs with
nanosecond brackets.

- **Structure**: DUSS response = 167 B: `00 0e 00` | device serial (14 B ASCII) | padding |
  `20 00` + 32 ASCII-hex chars (16 B value #1) | padding | `20 00` + 32 ASCII-hex chars
  (16 B value #2) | padding — verified byte-exact for all 124 DUSS responses. TA cmd 48
  outputs raw 16 B nonce (p1) + 16 B secret (p2).
- **Freshness/entropy**: every value unique (152/152 per field), no fixed byte positions,
  no constant XOR mask between the two fields, zero overlap between DUSS and TA value sets.
- **Derivation tests — zero hits**: unkeyed MD5/SHA1/SHA256/SHA512 of nonce, nonce-hex,
  serial±nonce; HMAC-MD5/SHA1/SHA256 with 16 candidate keys (serial ASCII, chip-id raw/ASCII,
  zeros, "DJI"/"zv300"/"WM CA", MD5/SHA256 of serial and cert DER, p12 salt) × 2 input
  forms; AES-ECB encrypt/decrypt with candidate keys; same battery on DUSS fields in both
  field orders.
- **Time derivation — zero hits**: 1,949,332 timestamp candidates (s/ms/µs resolutions ×
  LE/BE u64/u32/ASCII encodings × 3 hashes) tested against the 10 nanosecond-bracketed pairs.
- **Uniformity**: 4,864 value bytes (304 fields) — chi2 = 269.5 on df = 255 overall;
  per-byte-position chi2 mean 253.2 (min 214.7, max 285.5) — statistically indistinguishable
  from uniform random at this sample size.

**Conclusion**: the derivation is keyed with an unknown key inside the TA; outputs are
statistically indistinguishable from random and not time-derived. Known-pair material is
preserved for future cryptanalysis. **Exhausted for offline analysis without the key.**

## 2. cmd 24 `pkcs12_parse` — output-window exhaustion

8 KB output windows at offsets 0x1000 and 0x2000 (SHM_SIZE 16 KB): both return **only the
885 B DER certificate** (byte-identical to the preserved `device_cert.der`), followed by
7,307 zero bytes. No private-key material is emitted at any window size/offset tested.
**Exhausted** — cmd 24 is a certificate-only parse oracle.

## 3. cmd 25 `https_client_sign` — signing oracle campaign (28 live attempts)

Layout (trackB/R6): paramTypes `0x1ed` — p0 = data MEMREF_PARTIAL_INPUT, p1 = 256 B signature
MEMREF_PARTIAL_OUTPUT, p2 = VALUE_INPUT {a, b}; TA cmd id 0x19 into AMT TA
`e91c9402-…` (LOGIN_PUBLIC).

- **Pre-prime** (no cmd 24 earlier in the boot): all attempts → `ret=0xffff1000`
  (origin TRUSTED_APP; OP-TEE storage-not-available class).
- **Priming discovery**: after cmd 24 `pkcs12_parse` runs, cmd 25 returns
  **`0xffff0006` (BAD_PARAMETERS) instead** — and the change **persists across processes and
  TEEC sessions** (TA global/secure-storage state). Control probe in a later script without
  any priming still returned `0xffff0006`, confirming persistence within the boot.
- **Post-prime sweeps — all `0xffff0006`**: a/b ∈ {0,1,2}² (9 combos), data_len ∈
  {16, 20, 32, 64}, data = SHA256("OpenDJI oracle test"), UBUF/temp-memref variant
  (kernel `EINVAL` — never reached the TA).
- **Importer scan** (device `strings` over /system/lib*, /vendor/lib*, /system/bin,
  /vendor/bin): only `libamt_util.so` (exporter) and `libdji_secure.so` (PLT import via the
  `sec_tee_network_rsa_sign` thunk @ 0x20c70) reference `https_client_sign` /
  `https_check_private_key` / `sec_tee_network_rsa_sign`. No production caller with real
  a/b values exists in the scanned binaries; a/b semantics live inside the encrypted TA or
  an unpulled caller (glass side).
- **DUSS path to signing closed**: B0 reachability probe (sign_type=1, rejected pre-TA)
  returned 1 B `0xe3` → cert list NULL confirmed live (trackR6 inference verified).

**Conclusion**: signing oracle **not achieved**. The remaining unknowns are the a/b
semantics inside the encrypted TA and the unpulled production caller. **Exhausted within
pulled-binary knowledge.**

## 4. cmd 26 `https_check_private_key`

Layout (trackB): paramTypes `0x2dd` — two MEMREF_PARTIAL_INPUTs + VALUE_OUTPUT. Six input
variants after priming (cert/cert, zeros/cert, cert/zeros, p12/cert, cert/p12, d32/d32):
all `ret=0` with `value.a=1` — **non-discriminating** (same result for meaningless inputs).
**Exhausted.**

## 5. State-read oracles — exhausted by unit state

cmd 93/95/42 return zeros; cmd 33 state-gated; cmd 97/115/38 exist with distinct codes;
cmd 2 verdict oracle; cmds 20/21/22 ≈ invalid-id; cmds 11/54/63/34/9/94 bad-params.
New evidence 2026-12-19 that this unit is **unprovisioned for key operations**:
cid 0x01 dump shows **keyrepo pack version 0** (no keyrepo image), and the B0 probe shows
the **cert list is NULL**. The parked bad-params commands are consistent with being gated
on provisioned key state this unit lacks — **exhausted by state, not by layout**.

## 6. Read-only identifier dumps (new live results)

- cid 0x01 `sys_common_dev_ver_get_handler`: 31 B = `00 | 12 | 00×16 | 29 3b | 00 | 0a |
  <keyrepo pack version u32 LE = 0> | 01 00 00 00 | 00` (trackR7 layout verified live).
- cid 0x51 `sys_sec_djicare_req_rc_sn_chipid_receive`: payload[0]=0x02 → 12 B chip id
  `011468343659384150`; payload[0]=0x04 → 17 B product SN `8HAXMBF00136JX`
  (identifier-disclosing, read-only).
- cid 0x8e `query_msg_stats`: 1 B `0xe3` (unavailable in the cid-0x36 process).
- cid 0x0e heartbeat: 161 B, always zero (no peer table exists — trackR7).

## 7. Operational findings during the campaign

- **pid 2750 logging suppression** (hazard H14): sole owner of `@/duss/mb/0x1c04`
  (fd 7, inode 36567), 19 threads all in normal kernel wait states, no D-state, no crash
  artifacts — yet zero log lines since 14:02:36.798 local while answering probes correctly.
  Cause undetermined; response-based verification fully working; property toggle not
  recommended (init SIGKILL + possible bind failure).
- **Retroactive sweep clearance** (trackR8): the 0x00–0xFF cmd_id sweep fired **no
  state-changing operation** — all write paths are gated behind payload bytes the fixed
  8-byte probe did not select; only cid 0xe1 executed a real handler body (SN read +
  nonce query, read-only in normal world).
- **p12 password search complete**: ~155 G GPU candidates ([a-z]≤7, CS64 len 6,
  [a-z0-9] len 7) plus all CPU spaces — no match. Scoped negative strengthened.

## Evidence index

- `~/goggles-backup/n3-oracles-20261219/oracle-exhaustion-20261219/` — all batch logs
  (s20_batch, s20_100, ta_oracle_batch, cmd25_sweep, oracle_max, round3), analysis scripts
  (analyze_oracle.py, analyze_max.py), device scripts tarball.
- `~/goggles-backup/n3-oracles-20261219/duss/round2-20261219/` — B0 probe, read-only dumps,
  pid 2750 scan/status/wchan, probe scripts.
- Track reports R4–R9 in `~/goggles-backup/n3-oracles-20261219/`.
