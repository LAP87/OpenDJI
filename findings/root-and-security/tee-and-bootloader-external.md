# TEE research and bootloader-unlock context (Black Alps 2026)

[Boot and recovery research](README.md) · [Crypto and containers](crypto-and-containers.md) ·
[On-device fw_verify oracle](on-device-fw-verify-oracle.md) ·
[N3 root and persistence](n3-root-and-persistence.md) ·
[Runtime permissive surface](runtime-permissive-surface.md) ·
[N3 remaining tracks](../firmware/n3-remaining-tracks.md)

| Field | Value |
|---|---|
| Scope | External report review plus local applicability map for N3 (`e3t_zv300`), G3 (`e3t_zv902`), G2 (`e3t_zv900`), O4 (`e3t_za530`) and SDR 2 (`e4_dt501`); no exploit code or local hardware run |
| Date | 2026-12-25 |
| Method | **EXTERNAL** review of the Black Alps 2026 talk page/abstract and video; **STATIC/LOCAL** comparison with existing repository boot-chain, TEE/TA, crypto and root findings; **HYPOTHESIS** for untested cross-model applicability |
| Evidence | Talk: <https://blackalps.ch/ba-26/talk/cracking-open-a-dji-drone-from-locked-down-firmware-to-playing-with-tees>; video: <https://www.youtube.com/watch?v=RB8xh14DL0k> (accessed 2026-12-25); local links below |
| Limitations | No slides, thesis, code or transcript were retrievable on 2026-12-25 (YouTube showed no captions; ETH Research Collection was not searchable); talk wording is approximate from the video. The target build and TA hashes were not stated, and no CVE, DJI advisory or fixed build was cited. |

## Context

A community question on 2026-12-25 (stv0g) noted that **DJI bootloaders remain
locked** across the gear and asked whether TrustZone exploits are the remaining
R&D obstacle, citing the recent Black Alps 2026 student talk *Cracking Open a DJI
Drone: From Locked-Down Firmware to Playing with TEEs* (Nicolae Binică, ETH
Zurich; 2026-11-06). This page records what that public talk reports, what it
does **not** claim, and how it maps to existing OpenDJI evidence. It does not
claim a bootloader unlock or reproduce any exploit primitive.

## What the talk reports (**EXTERNAL**)

- **Target:** DJI **Mini 4 Pro** (2023), with an **E3T main controller** and
  TEE, a separate **E1E flight controller** with TEE, Sparrow 2 radio and
  OcuSync 4. The attack did **not** reach the flight controller; reported keys
  apply to the main-controller key domain only.
- **Access chain:** eMMC desoldering/reading showed plaintext filesystems and
  encrypted bootloaders. Static reverse engineering of 300+ DUML commands
  across 27 binaries preceded an LLM-assisted DUML fuzzer; a microSD
  log-compression command injection yielded a `dji_services` shell. A runtime
  kernel-memory write via `/dev/mem` bypassed SELinux in RAM. DUML over USB bulk
  is unauthenticated.
- **TEE/TAs:** four TAs on the target — AMT (RPMB key derivation), FW-Verify
  (signature/decryption), NFZ and ADS-B. From a TA heap equality oracle, the
  speaker reports arbitrary read, arbitrary write with side effects, a stack
  canary leak and ROP inside the TEE TA, then `derive_key` to obtain ~26 keys
  from the main-controller root secret. Primitive slides list RPMB read/write,
  UNRD records, a TBIE image-encryption key derived from the HUK and IMAH
  auth-key read.
- **Reported outcomes:** code execution in the TEEs, DM-verity disabled, keys
  dumped, a TEE TOCTOU decrypting files in the same key domain and a log
  decryption oracle (identity-certificate recovery/impersonation and MAC
  forgery for Care/anti-theft binding were mentioned; not all ~26 keys were
  analysed). The final slide marks **SELinux and DM-Verity red, Secure Boot
  green**. Findings were submitted to DJI's disclosure/bounty process with no
  public fix status, CVE or timeline stated.
- **Not claimed:** BootROM, eFuse/OTP, TZASC, TZOS/EL3 or boot-verifier access;
  no signing-key compromise or signed-boot bypass; no claim that the derived
  keys sign a PRAK boot image or cross key domains. The talk is **TA-level
  secure-world code execution**, not a bootloader unlock.

## Local baseline and applicability (**LOCAL** / **HYPOTHESIS**)

Local boot chains, TEE inventory and roots are documented in
[lk-boot-and-slot-fallback](lk-boot-and-slot-fallback.md) §1–§3,
[crypto-and-containers](crypto-and-containers.md),
[update-engine-repair](update-engine-repair.md) §2.2/§5,
[on-device-fw-verify-oracle](on-device-fw-verify-oracle.md),
[zv300-post-closeout-deep-dives](../firmware/zv300-post-closeout-deep-dives.md) §3–§5,
[N3 root and persistence](n3-root-and-persistence.md),
[N3 SD-card OS](../firmware/n3-sd-card-os.md) and
[N3 runtime-permissive audit](n3-runtime-permissive-live-audit.md).

- **N3 boot chain:** `mmcblk0boot0`/`boot1` hold signed `IM*H` v2 LK images
  (`auth_key=PRAK`, `enc_key=TBIE`, RSA-3072, plus `M7firmware`). Outer TBIE
  unwraps with published `TBIE-2021-08`, but the payload stays high-entropy due
  to an inner eFuse-keyed layer; recovery verifies the OTA and a TEE/RPMB
  anti-rollback counter. The AP chain is signed/encrypted, A/B and locked.
- **N3 TEE surface:** live DT exposes `linaro,optee-tz`, CryptoCell-712,
  `tzasc@f5f00000` and reserved secure regions; OP-TEE 3.2.0 runs. N3 `0900`
  `/vendor/ta` has only encrypted `djita.ta` (fw_util TA) and `teeta.ta`
  (keyrepo/AMT TA). The existing `dji_fw_verify` oracle unwraps official
  `UFIE` `2805` packages but did not test the packaged TAs; keyrepo/AMT returns
  `0xffffffff`, and no keyrepo image was recovered.
- **Normal-world roots only:** DUML/DCS/`sys_perf`/SELinux-permissive and
  one-shot manual `kexec` SD-OS are live-verified, but none replaces the signed
  AP boot chain. `/dev/mem` RAM reads are `EPERM` on N3 `0900`, `/dev/fmem` is
  read-only, and TZASC/secure-region probes previously reset the unit.

| Product | Host SoC | Local TEE/TA evidence | Boot state | Applicability of the talk |
|---|---|---|---|---|
| **N3 ZV300** (`e3t_zv300`) | E3T | OP-TEE 3.2; `djita` fw_util + `teeta` keyrepo/AMT; `TEE_UNRD_*`/RPMB model | Signed PRAK/TBIE chain, double-encrypted LK, A/B, L2 + RPMB anti-rollback | **Lead only:** the keyrepo/AMT TA is analogous to the talk's AMT TA; bug parity and TA version are unverified (2 vs 4 TAs). |
| **G3 ZV902** (`e3t_zv902`) | E3T | OP-TEE 3.2/tee-supplicant live; per-build `/vendor/ta` inventory not audited | Signed boot; live root/SD-OS left secure world unchanged | Same E3T class; audit G3 TA binaries before drawing conclusions. |
| **G2 ZV900** (`e3t_zv900`) | E3T AP + Pigeon radio die | fw_verify TA live; Pigeon keyrepo TA; AP TA set unmapped | Signed AP boot; Pigeon LK readable/volatile mode 0 on separate die | Older AP TEE unknown; Pigeon bypass is **not** AP unlock. |
| **O4 Air Unit** (`e3t_za530`) | E3T | Four OP-TEE TAs; `/dev/mem` SELinux patch live on build `29696` | Signed/encrypted `normal`/`tos`/`scp`; LK RPMB checks | **Highest architectural match** (E3T + four TAs); TA parity unverified. |
| **SDR 2 DT501** (`e4_dt501`) | Eagle4 | Strict `/dev/mem`, `sig_enforce=Y`, no `sys_mod`; TEE inventory unmapped | Signed verity boot; runtime permissive via `core_pattern` | Not directly applicable; do not extrapolate E3T results. |

## What an actual unlock or persistent unsigned boot requires

1. **Break the signing root** (PRAK/secure-boot verifier bypass, signing-key
   compromise, or a BootROM/eFuse/OTP primitive). The AP chain is anchored in
   signed LK/recovery and OTP/eFuse with no AP BootROM rescue.
2. **Or control above the TA sandbox** (TZOS/EL3/ATF compromise or
   reboot-surviving boot-policy/secure-storage manipulation). The talk shows
   ROP inside an AMT TA, not TZOS/EL3; whether RPMB/`derive_key` access can
   affect boot verification is **HYPOTHESIS**.
3. **Signing capability, not just decryption.** The reported keys decrypt
   firmware/logs and forge some MACs; the talk does not show they sign a PRAK
   boot image or work across key domains.
4. **Defeat recovery/rollback gates.** Recovery package signatures and the
   TEE/RPMB anti-rollback counter must be satisfied; `rpmb_write` was called
   irreversible and is not a safe unlock primitive.

## Safe research plan (owned hardware only; no exploit instructions)

- **Gate 0 — offline triage:** inventory `/vendor/ta` UUIDs/sizes/dates and
  client TA surfaces (`libamt_util.so`, `libfw_util_ca.so`, `libunrd`,
  `dji_upgrade`, `dji_fw_verify`, `libeagle_md_up.so`) across archived N3, G3,
  G2, O4 and DT501 trees; compare keyrepo/AMT TA presence and command classes.
  Metadata only — do not attempt guessed-key TA decryption or fuzzing.
- **Gate 1 — read-only preflight:** on an owned rooted unit with a verified
  backup kit, record baseline `unrd`/slot/`EXT_CSD`, `/vendor/ta` hashes,
  `/dev/tzlog`, `teec.log` and normal TA session metadata. Do **not** send
  malformed TA requests, probe TZASC/secure regions, or touch RPMB/eFuse/OTP or
  boot partitions (an earlier N3 `fw_util` probe panicked OP-TEE; secure-region
  `/dev/fmem` reads caused reset).
- **Gate 2 — offline emulation only:** if own-device TA payload access is
  lawfully available, reproduce candidate classes in an offline TEE/TA emulator
  (the cited direction) with client-derived harnesses; never fuzz TAs on the
  goggles.
- **Gate 3 — minimal proof after review:** only if emulation confirms a
  read-only primitive, test a spare owned unit with written stop conditions, no
  writes/RPMB/production-key derivation/bootloader/env/TZASC/OTP access,
  two-person review, verified backup/restore and vendor disclosure first.
- **Separate bootloader track:** static analysis of LK/TZOS/boot-verifier
  policy; UART/JTAG/SWD/BootROM only on sacrificial owned hardware behind
  `safe_restore` gates; never blind eFuse/OTP or both boot partitions.

## Open questions

1. Which Mini 4 Pro build/TA version was used, and can the AMT/keyrepo bug
   class exist in N3 `teeta`/G3/O4 builds? (Not stated; local TAs are
   encrypted.)
2. Did TEE code execution reach only the TA sandbox or also TZOS/EL3? Does
   DM-verity disablement survive reboot? (Not stated.)
3. Are the ~26 keys device-unique HUK derivatives or product-wide? This
   affects key-search expectations and cross-device impact.
4. What is DJI's fix/disclosure status? Re-check the talk page, ETH archive and
   DJI advisories when search access permits.
