# N3 Live TA Oracles — 2026-12-19 (cmd 24 certificate extraction, cmd 48 secret oracle, state reads)

> **Update 2026-12-19 (later the same day):** full oracle exhaustion campaign — see
> [n3-oracle-exhaustion-2026-12-19.md](n3-oracle-exhaustion-2026-12-19.md): 152 derivative-oracle
> pairs analyzed (no derivation hit), cmd 24 window exhaustion, cmd 25 signing campaign with the
> priming discovery, cmd 26, and state-gating evidence (keyrepo ver 0, cert list NULL).

Live results from raw `/dev/tee0` invokes (`tools/root/tee_probe.c`) against the AMT trustlet
`e91c9402-64a0-470f-88e7-bf5d3c606b6a` on N3 (ZV300/e3t) fw `01.00.0900`, adb root shell
`u:r:su:s0`, 2026-12-19. Command layouts were solved statically from `libamt_util.so` /
`libfw_util_ca.so` disassembly (see [n3-tee-amt-ta.md](n3-tee-amt-ta.md) and the layout tables
quoted below); every result below was executed on hardware. Raw logs preserved at
`~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/`.

---

## 1. Cmd 24 `pkcs12_parse` — device certificate extracted WITHOUT the p12 password (headline)

**Layout** (wrapper @ `libamt_util.so` `0xa2b0`, paramTypes `0xed`): p0 = INPUT memref holding the
**entire PKCS#12 file blob** (size = file `st_size`), p1 = OUTPUT memref (same size; actual length
written back). **No password parameter exists** — the real caller `generate_verify_file` @ `0x11a40`
invokes `pkcs12_parse("/factory_data/device.p12", "/tmp/device.der")`, i.e. the TA parses the
device's password-protected PKCS#12 with **no password supplied from the normal world**.
⚠️ **HYPOTHESIS (inference):** that the password/key material comes from inside the TA (rather
than, e.g., MAC verification being skipped or the password being empty) is not directly proven —
the live facts are the missing password parameter and the successful parse; proof would be
recovering the password from the TA binary or observing MAC verification inside the TA.

**Live probe** (device.p12 = 2479 B = `0x9af`):

```
./tee_probe 18 h:0:<device.p12 hex> m5:0:9af m6:1000:9af d:1000:9af
→ INVOKE ret=0, output = 885-byte DER X.509 certificate + zero padding
```

**Extracted certificate** (raw DER preserved at `~/goggles-backup/n3-oracles-20261219/live-survey/device_cert.der`):

| Field | Value |
|---|---|
| Subject | `C=CN, ST=GuangDong, L=ShenZhen, O=zv300, CN=8EJXMBD0A108SP` (board id), `DC=8HAXMBF00136JX` (device serial as domainComponent) |
| Issuer | `CN=WM CA, O=DJI WM, L=ShenZhen, ST=GuangDong, C=CN` (DJI WM certificate authority) |
| Serial | `D59ACFB11B2CEF21CDCC57205C63A107` |
| Validity | notBefore `1924-12-13 08:06:53 UTC` → notAfter `2074-11-06 08:06:53 UTC` (DER GeneralizedTime `19241213080653Z` / `20741106080653Z`) — 150-year validity |
| Public key | RSA-2048, `sha256WithRSAEncryption` |
| Extensions | Basic Constraints CA:FALSE |

**Consequences:**
- The p12 password is **not needed** to obtain the device identity certificate — the TA is a
  parse oracle for `/factory_data/device.p12`. This closes the "device.p12 password recovery"
  open question ([n3-tee-amt-ta.md](n3-tee-amt-ta.md) §9) for the certificate half.
- The private key was **not** returned by cmd 24 (output is the certificate only; the
  `[GEN VERIFY] pkcs12 cert pri key is not exist` string in `libamt_util.so` shows the production
  flow checks private-key presence inside the p12). The private key is believed to remain usable
  only inside the TA (⚠️ inference — no live signing oracle demonstrated yet: cmd 25
  `https_client_sign` returned `0xffff0006` in §5 and cmd 26 `https_check_private_key` was
  non-discriminating in §3).
- `/tmp/device.der` (the runtime extract path) is exactly this certificate in DER form.

## 2. Cmd 48 `cloud_get_device_secret` — live per-call oracle (fresh nonce + value every call)

**Layout** (wrapper @ `0xcb60`, paramTypes `0xee1`): p0 = VALUE_INPUT `{a = type}`, p1 = OUTPUT
16 B (nonce), p2 = OUTPUT 16 B ("device secret"). Real caller:
`sec_cmd_comm_network_event_handler` @ `libdji_secure.so` `0x2a630` (type = `*(u32*)(request+6)`,
sizes 16/16; logs `"nonce in device secret is %s"` / `"device secret in device secret is %s"`).

**Live probe:** `./tee_probe 30 v1:<type>:0 m6:0:10 m6:20:10 d:0:10 d:20:10`

| type | ret | nonce (p1, 16 B) | secret (p2, 16 B) |
|---|---|---|---|
| 0 (run 1) | 0 | `<redacted>` | `<redacted>` |
| 0 (run 2) | 0 | `<redacted>` | `<redacted>` |
| 1 | 0 | `<redacted>` | `<redacted>` |
| 2 | 0 | `<redacted>` | `<redacted>` |
| 3 | 0 | `<redacted>` | `<redacted>` |
| 4 | 0 | `<redacted>` | `<redacted>` |
| 0xff | 0 | `<redacted>` | `<redacted>` |

Raw hex values redacted in this document; structure unchanged (each nonce and each value is
16 B = 32 hex chars, and every value is fresh per call — type 0 run 1 ≠ run 2). Raw pairs
preserved in `~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/`
(`t_c48_t0.log`, `u_c48_t0b.log`, `t_c48_t1.log`, `u_c48_t2.log`, `u_c48_t3.log`,
`u_c48_t4.log`, `u_c48_tff.log`).

**Verdict:** ret=0 for every type tried (0–4, 0xff — the TA does not filter the type at this
layer), but **both outputs are fresh values on every call** (type 0 run 1 ≠ run 2). Cmd 48
is therefore a **per-call oracle** (nonce + value produced inside the TA), **not** a static
secret dump. ⚠️ **Inference:** that the values are *derived from device secret material* (i.e. a
derivative/MAC oracle) rather than pure per-call randomness is unproven — the derivation is
unknown; proof would be reproducing an output offline from known inputs and the device secret.
Captured (nonce, value) pairs are preserved as known-pair material for offline analysis if the
derivation ever becomes known (raw logs: `~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/`).
Sensitive: treat as device-specific oracle output.

## 3. State reads that work live

| Cmd | Name | Probe | Result |
|---|---|---|---|
| 93 (0x5d) | `lock_status_get` | `m6:0:40` | **ret=0**, 64 B all zeros — no lock provisioned |
| 95 (0x5f) | `lock_license_get` | `m6:0:100` | **ret=0**, 256 B all zeros — no license provisioned |
| 42 (0x2a) | `dji_ssd_get_status` | (no params) | **ret=0** |
| 97 (0x61) | `lock_license_rpmb_verify` | `v2` | ret=`0xffff0008` (distinct from invalid-id control `0xffff0006` → command exists; state inconclusive) |
| 115 (0x73) | `plt_access_control_device_password_state` | `v2` | ret=`0xffffffff`, value.a=0 (exists; error state) |
| 33 (0x21) | `sec_debug_generate_internal_msg` | `v1:<type>:0 m6:0:<cap>` | type 0 → `0xffff0006`; **types 1/2 → `0xffffffff`** (layout accepted, state-gated: `sec_debug_state`=0) |
| 38 (0x26) | `dji_ssd_get_challenge` | `m7:0:4c` | ret=`0xfffffffa` (exists; distinct from control) |
| 2 (0x02) | `check_onetime_auth_msg` | `m5:0:b4` (180 B zeros) | ret=0, **verdict written to value.a = `0xffff0007`** — layout accepted, verdict oracle works (distinguishes validation stages) |
| 26 (0x1a) | `https_check_private_key` | two INPUT memrefs + `v2` | ret=0, value.a=**1** for (cert,cert), (zeros,cert), (cert,zeros) — **non-discriminating in this form** (returns 1 for all inputs tried) |

## 4. Controls — commands almost certainly absent or unreachable

Invalid command id `0xffff` answers `ret=0xffff0006 origin=4`. Commands **20 (0x14), 21 (0x15),
22 (0x16)** answer **byte-identical** to that control with `v2` — combined with the static finding
that no wrapper exists for ids 20/21/22/29/36/37/43/44/98/99/105–110/113 in any pulled binary,
these command ids are **almost certainly absent or unreachable** on this TA build: responses
identical to invalid command id `0xffff` (`ffff0006`). This is a scoped negative (this unit, fw
`01.00.0900`, `v2` layout, 2026-12-19), not a proof of non-existence.
Always run an invalid-id control before concluding a command exists: `0xffff0006` is the TA's
generic wrong-layout/unknown-command answer.

## 5. Layouts accepted statically but still bad-params live (2026-12-19)

| Cmd | Name | Tried |
|---|---|---|
| 11 (0x0b) | `dji_export_secondary_key` | `m7:0:e+m7:20:10` zeros; 14-char ASCII serial `8HAXMBF00136JX` and board id `8EJXMBD0A108SP` as input (0xff, 0xed and mixed direction variants); len 1/9/14 — all `0xffff0006` |
| 54 (0x36) | `dji_device_bind_get_security_sn` | in 0x10/0x20 zeros, serial ASCII, out 0x20/0x40 — `0xffff0006` |
| 63 (0x3f) | `dji_generate_device_passwaord_flyctrl_mac` | serial/board-id/zeros 14 B in, 16 B out — `0xffff0006` |
| 34 (0x22) | `sec_debug_verify_internal_msg` | msg1 = 104 B CBPR clear message (cmd 61 output), msg2 = 0x73 zeros — `0xffff0006` |
| 25 (0x19) | `https_client_sign` | data `HELLO` 5 B, 256 B out, selectors (0,0)/(1,0) in both param orders — `0xffff0006` |
| 9 (0x09) | `dji_generate_active_mac_msg` | serial + 16 B zeros in, 32 B MAC out — `0xffff0006` |
| 94 (0x5e) | `country_code_get` | cap 4 → `0xffff0007` (SHORT_BUFFER — output larger than 4 B); cap 8/0x10 → `0xffff0006` — exact capacity still unsolved |

These commands exist (wrappers verified in `libamt_util.so`) but require exact input content,
fixed sizes or provisioned state we have not matched. Cmd 11/54/63/25 remain the most interesting
(key export, security SN, device-password MAC, signing oracle).

## 6. Method notes

- All invokes run backgrounded with `timeout` + per-test logs (OP-TEE RPC without a supplicant
  can block in D-state; no D-state processes remained after any batch).
- `tee_probe` assigns params in spec order; paramTypes nibbles are LSB-first
  (1/2/3 = value in/out/inout, 5/6/7 = temp memref, 0xd/0xe/0xf = registered partial
  in/out/inout → probe `m5`/`m6`/`m7`). Commands whose layout uses **p3 while p1/p2 are NONE**
  (cmds 47, 77–79, 100, 102, 103) cannot be expressed by the current `tee_probe` — a 3-line
  NONE-slot patch is documented in the layout tables (preserved at
  `~/goggles-backup/n3-oracles-20261219/trackB-ta-layouts.md`).
- Sensitive material handling: the extracted certificate is public-key material (preserved raw in
  the backup dir); cmd 48 outputs are ephemeral per-call values (derivation unproven, see §2).
  No private key material was obtained in this session.

## 7. Update — key-extraction track results (same session, later batches)

**p12 password search (offline, host-side):** a validated PKCS#12 KDF+MAC cracker (cross-checked
byte-exactly against openssl) tested 2,028 identity-derived candidates (serial `8HAXMBF00136JX`,
board id `8EJXMBD0A108SP`, chip_sn `011468343659384150` in all encodings, build strings,
HMAC/MD5/SHA derivations), a 40.7M mutation dictionary, 111M numeric PINs (len 1–8) and 1.09B
exhaustive `[A-Za-z0-9?!]` len 1–5 — **no match** against the SHA-1 MAC (iter 1, salt
`550698b325ee8800`). The exhaustive search completed 2026-12-19 with no match: the GPU cleared [a-z] len 1–7
(8.03 G), CS64 len 6 (68.7 G) and [a-z0-9] len 7 (78.4 G) — ~155 G candidates total, all
jobs ended rc=2 (no match; host log `/tmp/zv900/gpu/gpu_jobs.log`). **Scoped negative
(finite search — not a proof of absence):** everything listed above was searched offline on
2026-12-19 against the SHA-1 MAC of the `/factory_data/device.p12` pulled from this unit (N3
ZV300/e3t, fw `01.00.0900`); no match within those finite candidate spaces. Absence beyond the
searched spaces — longer passwords, other charsets, or a password held only inside the secure
world — was **not** proven, and no search of normal-world file locations for a stored password
copy is documented in this session. Live-verified fact: the TA parses the p12 inside the secure
world with no password parameter (cmd 24, §1), so the password is only needed for *offline*
parsing. p12 provenance: the file's format fingerprint is reproduced exactly by
`openssl pkcs12 -export -legacy -iter 2048 -nomaciter` (RC2-40 cert bag + 3DES key bag, MAC sha1
iter 1, plaintext localKeyID). ⚠️
**HYPOTHESIS (inference):** "produced by an OpenSSL-based factory script" — a format match is
consistent with that provenance, not proof of it; proof would be recovering the actual factory
script/tooling or its production logs. ⚠️ **HYPOTHESIS (conditional):** if the password is ever
cracked, the 3DES key bag is expected to yield the device private key offline — the bag is still
encrypted and its contents have not been seen; proof would be decrypting the bag and matching
the key against the certificate's RSA-2048 public key. That remains the top offline prize.

**Cmd 11 `dji_export_secondary_key` — additional live negative (scoped):** key-name inputs
(`TBIE`, `UFIE`, `PRAK`, `device`, `zv300`, `e3t`, `teeta`, `djita`) NUL-padded to 14 B with the
wrapper-exact `0xff` inout shape, and exact-length names (4/5/6/14 B) with the `0xed` in/out
shape — **all return `0xffff0006`**. Combined with §5, cmd 11 rejects every layout/content
combination tried on this unit; it likely requires provisioned state (keyrepo pack — absent here,
cmds 65/67 return `0xffffffff`) rather than a different layout. Parked.

**Cmd 94 `country_code_get`:** capacity sweep 4/5/6/8/0x10/0x20/0x40 — only cap 4 answers
`0xffff0007` (SHORT_BUFFER), all others `0xffff0006`; exact contract unsolved. (The country code
is independently readable from `us.db` `geo_country_code`, see
[n3-config-survey-2026-12-19.md](n3-config-survey-2026-12-19.md) §3.)

**TBIE/UFIE assessment (static):** all local containers (both `/vendor/ta/*.ta`, airunit images)
are entropy-7.999+ sealed `IM*H` v2 (PRAK/TBIE); no public key opens them (consistent with
[crypto-and-containers.md](crypto-and-containers.md)). Assessment: the keys live in the **TA
keyrepo pack** (cmds 64–67; not provisioned on this unit) and/or derive from **efuse-fused
material** inside the TZ — not from any normal-world file.

## 8. Update — GPU password search (HIP, RX 9070 XT)

The offline p12 password search was moved from CPU to GPU: `tools/crypto/p12gpu.cpp`
(HIP kernel: RFC 7292 KDF ID=3 + HMAC-SHA1 over the authsafe octet content, candidate
generation on-device, MAC input staged in shared memory) with `tools/crypto/p12prep.py`
as the DER/config front-end. Validated end-to-end against openssl known-password files
(`-legacy -iter 2048 -nomaciter`; found `ab12` and `zx9qwv7u`) and cross-checked against
the CPU reference on non-matching spaces. Measured **~29 M candidates/s on the RX 9070 XT**
(gfx1201, ROCm 10.2) vs ~57 k/s single-thread CPU (~500x). An optimization pass initially
broke the SHA-1 length encoding (32-bit shift UB) — caught by the known-password
validation, fixed by computing the length field in 64-bit; always re-validate after
kernel changes before trusting negative results.

Search status at doc time: CPU had already cleared CS64 len≤5, [a-z0-9] len≤6, hex len≤8
and numeric 9–10 (no match); the GPU driver then runs [a-z] len≤7, CS64 len=6 (~69G) and
[a-z0-9] len=7 (~78G) — logs at `/tmp/zv900/gpu/gpu_jobs.log` on the lab host. If the
password is found, the 3DES key bag should yield the device private key offline (same ⚠️
hypothesis as §7 — bag contents unseen; proof = decryption + match to the certificate public
key) via `openssl pkcs12 -legacy -in device.p12 -nodes -passin pass:<pw>`.
