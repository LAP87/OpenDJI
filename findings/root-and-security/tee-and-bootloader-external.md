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
| **N3 ZV300** (`e3t_zv300`) | E3T | OP-TEE 3.2; 2 packaged TAs (`djita` fw_util, `teeta` keyrepo/AMT) with identical payload bytes across `0900`–`1300`; 4 TEEC client UUIDs (Gate 0); `TEE_UNRD_*`/RPMB model | Signed PRAK/TBIE chain, double-encrypted LK, A/B, L2 + RPMB anti-rollback | **Lead only:** the keyrepo/AMT TA is analogous to the talk's AMT TA; bug parity and TA version are unverified (2 packaged TAs vs the talk's 4). |
| **G3 ZV902** (`e3t_zv902`) | E3T | OP-TEE 3.2/tee-supplicant live; 2 packaged TAs with the same UUIDs and encrypted payload bytes as N3 across `1400`/`1600`; 4 TEEC client UUIDs (Gate 0) | Signed boot; live root/SD-OS left secure world unchanged | Same E3T class; wrapper signatures differ from N3 and TA bug parity is unverified. |
| **G2 ZV900** (`e3t_zv900`) | E3T AP + Pigeon radio die | fw_verify TA live; AP 2 packaged TAs (`09db…`/`e91c…`) + 4 TEEC client UUIDs; Pigeon keyrepo TA publicly decrypted | Signed AP boot; Pigeon LK readable/volatile mode 0 on separate die | Older/different AP TA payloads; Pigeon bypass is **not** AP unlock. |
| **O4 Air Unit** (`e3t_za530`) | E3T | Four OP-TEE TAs live-reported (no archived `/vendor/ta` tree); `/dev/mem` SELinux patch live on build `29696` | Signed/encrypted `normal`/`tos`/`scp`; LK RPMB checks | **Highest architectural match** (E3T + four TAs); identities/parity unverified offline. |
| **SDR 2 DT501** (`e4_dt501`) | Eagle4 | Strict `/dev/mem`, `sig_enforce=Y`, no `sys_mod`; no archived tree; TEE inventory unmapped | Signed verity boot; runtime permissive via `core_pattern` | Not directly applicable; do not extrapolate E3T results. |

## Static Gate 0 triage (**STATIC**, 2026-12-25)

Offline inventory of archived plaintext N3/G3/G2 trees, the public O4 package and
TA client surfaces. No device/USB/RF access, target execution, guessed-key TA
decryption or TA probing was performed. Archive roots inspected:
`opendji-archive/artifacts/{zv300-0900,fw-1000,fw-1400zv902,fw-0400za530}`,
`~/.opendji-safe/zv300/plaintext/01.00.{1100,1300}`,
`~/.opendji-safe/g3-1600-full/full`, and
`~/.opendji-safe/zv900/plaintext/01.{01..15}.0000`. No O4 `/vendor/ta` tree or
DT501 plaintext tree/package was present.

### `/vendor/ta` containers

Every archived `/vendor/ta` directory inspected contains only two UUID filenames
(Pigeon has only `e91c…`): `09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (header
name `djita`) and `e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (header `teeta` on
N3/G3, `djita` on G2 AP/Pigeon). All are `IM*H` v2 `TZTA`, one encrypted chunk,
224 B header, 384 B signature, auth `PRAK` (`auth_alg 0x40003`; Pigeon
`0x40002`), enc `TBIE`, and payload digest matching the encrypted payload.
Payloads were not decrypted. N3/G3 declare `plain_cksum 0xbfc256a7` (`djita`) and
`0x3d519b1f` (`teeta`); G2 AP `djita` `0x9d861de4`, G2 AP `e91c` `0x41643cd0`;
Pigeon `e91c` `0x3089e709`.

| Tree (build) | TA | Size (B) | Header date | SHA-256 |
|---|---|---:|---|---|
| N3 `0900` (`29024`) | `djita` `09db…` | 203,296 | 2023-07-17 | `1bc92808c1edced29e4b2e3a2f796bb61c2136de8d0a8aa2250a594b3b806e6c` |
| N3 `0900` (`29024`) | `teeta` `e91c…` | 284,384 | 2025-04-11 | `b60ae3409bb2a520be755f579a376bac2711a35a2e3b4f853d6a84068803b408` |
| N3 `1000` (`32056`) | `djita` `09db…` | 203,296 | 2023-07-17 | `17768c13cdc824b99a47b322895a54a8b9a0452fcefaebb4a57b5c2d93039a48` |
| N3 `1000` (`32056`) | `teeta` `e91c…` | 284,384 | 2025-04-11 | `a4035194bd852fe785a410c69f5b2b5867432514680f4358b65a4544f23bc0a3` |
| N3 `1100` (`35808`) | `djita` `09db…` | 203,296 | 2023-07-17 | `a852d9e0a24491b60a65cf6aad058c24acd4dccce15e4e3ebc98ef38ce6fe50f` |
| N3 `1100` (`35808`) | `teeta` `e91c…` | 284,384 | 2025-04-11 | `aed0caff3731796c2127f34ca7b2aee0c0c72eaf5cde5015bbdbdfc6d6e62295` |
| N3 `1300` (`38448`) | `djita` `09db…` | 203,296 | 2023-07-17 | `b3427fa8869779b3dfdfb846603aed7efb47f6324dab290c04b2e439848d8793` |
| N3 `1300` (`38448`) | `teeta` `e91c…` | 284,384 | 2025-04-11 | `9f759da198488e01dc4ae950c30caca4d69a26a1e3c8be7b308570a69d96bb4e` |
| G3 `1400` (`32055`) | `djita` `09db…` | 203,296 | 2023-07-17 | `b6addddedc0a099b56bd4b7abb5bba9d29a9620141416d77ef32168bdfd10eaa` |
| G3 `1400` (`32055`) | `teeta` `e91c…` | 284,384 | 2025-04-11 | `726083050eabc0d60d0a9241a250332006e22e8b5662d05d959de03f649af95b` |
| G3 `1600` (`38460`) | `djita` `09db…` | 203,296 | 2023-07-17 | `65fdeb9af4de591aaec001fc138415f501b64e28093ee1143c57b95599642ea0` |
| G3 `1600` (`38460`) | `teeta` `e91c…` | 284,384 | 2025-04-11 | `436578aa1f1a2aebaff7d70569577665a209849f5d3b573a0fd47a5e8aaa7841` |
| G2 `0112` AP | `djita` `09db…` | 203,296 | 2022-05-13 | `84d83db511630f8cb8c4626f5060c5dbfd8c154e0fba4db598e201f4c077bd28` |
| G2 `0112` AP | `djita` `e91c…` | 263,296 | 2023-10-31 | `aaf3b6dd67ff542664f26183050aab482851e27f410d1f758f1f4ea06f5a61a7` |
| G2 `0115` AP | `djita` `09db…` | 203,296 | 2022-05-13 | `a7a3a41f5fae251ca31d1edd9d6d337feb06488db838ac49d444315254ad441c` |
| G2 `0115` AP | `djita` `e91c…` | 263,296 | 2023-10-31 | `11f1cc76aa490266d025ec5015015e05615863869570c8ce8fa63bf6a59b00e2` |
| G2 Pigeon (`0112`/`0115`) | `djita` `e91c…` | 175,328 | 2022-05-13 | `9791c4afa4d780e07e9d3de966cb9c062b1f1757ac01db7c28ad3dde6db0f359` |

- N3 `0900`–`1300` share identical TA headers and encrypted payloads per TA; only
  the 384-byte PRAK signature changes per build. G3 `1400`/`1600` behave the same.
  N3 and G3 share byte-identical encrypted payloads (`djita` SHA-256
  `c4d2351defecd1a0e534a7c0f297b147137857819abf4bed7412e7b30eeef4e5`; `teeta`
  `4baff1efea1bd68914e38184134b3d3431031b9c4d08831127a2ddfde5d16b3d`) while
  wrapper headers differ at `0x0c`, `scram_key` (`0x30`–`0x3f`) and `encr_cksum`
  (`0x6c`); whether one key decrypts both is untested.
- G2 AP both containers use header name `djita`. Across public `01.01`–`01.15`,
  `09db…` keeps a 203,296 B/unchanged payload with a wrapper-header change at
  `01.10`; `e91c…` changes at `01.03` and `01.09` (251,008 → 255,104 → 263,296 B;
  dates 2022-08-05, 2022-10-21, 2023-10-31).
- G2 Pigeon `e91c…ta` is a separate 175,328 B/2022-05-13 TA (`sig` 256), publicly
  decrypted with `TBIE-2020-02` in the archived Pigeon analysis (`HSTO` + ELF32
  keyrepo TA, `TEE_UNRD_*`/RPMB); radio-die only, not AP.
- O4 public `fw-0400za530/za530_0802_v10.00.17.07_20260414.ar1.pro.fw.sig` is a
  single encrypted `0802`/`E3T` `PRAK`/`UFIE` container (`anti=1`, date
  2026-05-07, SHA-256 `878ae660555723076e8e8b9b743ae99a62be2cd992994663da6557a965b25ae3`);
  no O4 `/vendor/ta` plaintext tree exists in the archive. DT501 has no archived
  package/tree.

### TA client surfaces

Four libraries import `libteec.so` and pass four distinct `TEEC_UUID` values;
only the first two have packaged `.ta` containers in archived `/vendor/ta`.

| Client (embedded UUID) | Packaged `.ta`? | Visible surface (STATIC) |
|---|---|---|
| `libfw_util_ca.so` (`09db16c0-873b-4fed-b87ea5d2b86293a2`) | yes, all N3/G3/G2 AP | Exports `fw_util_verify`, `_load`, `_verify_load2ion`, `_verify_init`, `_verify_update`, `_verify_final`, `_verify_init_ext` (commands 0–6 per N3 disassembly and archived deep dive); wrapped by `libfw_util.so` and the `dji_fw_verify` CLI (`-n -c -s -o -d -D -v -V`). Byte-identical across N3 `0900`–`1300` and across G3 `1400`/`1600`; `dji_fw_verify` is 7,584 B on N3 vs ~68 kB on G3/G2. |
| `libamt_util.so` (`e91c9402-64a0-470f-88e7bf5d3c606b6a`) | yes (`teeta` N3/G3; G2 AP `e91c…` header `djita`) | 103 defined exports on N3/G3 (identical sets) vs 74 on G2 AP/Pigeon. N3 command map includes keyrepo `0x40` update pack, `0x41` pack version, `0x42` read key, `0x43` key length; UNRD set/get `0x07`/`0x08`, upgrade UNRD `0x11`/`0x23`; RPMB key inject `0x06`, active RPMB `0x0e`/`0x0f`, anti `0x54`, clear msg `0x3d`/`0x3e`, license verify `0x61`; derive log/ADS-B keys `0x0d`/`0x10`, export secondary key `0x0b`. N3/G3-only exports include `amt_efuse_bit_rw` `0x6f`, `anti_rs_*` `0x64`–`0x68`, license/model/GPS/flyctrl-filter commands. |
| `libadsb_util.so` (`ad09a153-f7b6-4dea-8d30-34d070d0dc73`) | no matching `.ta` file | AES-CCM `dji_aes_ccm_setkey` `0x11`, `encrypt_and_tag` `0x12`, `auth_decypt` `0x13`, `auth_multi_package_dec` `0x14`; same UUID on AP and Pigeon. |
| `libsec_util.so` (`b1183fe7-4a3a-4e3c-9afc-7b3da17fcb1b`) | no matching `.ta` file | Passcode `set`/`verify`/`change`/`clear`/`format`/`protect_status` (commands `0`–`5` on N3); same UUID on AP N3/G3/G2. |

- **NFZ:** no TEEC client UUID or `.ta` named NFZ was found; `nfz` strings occur
  only in userland apps/configs (`dji_glasses`, `dji_agent`, `libapp_util`, etc.).
- `libunrd.so` is a `/dev/unrd` ioctl wrapper (not a TEEC client). `dji_upgrade`
  and `libeagle_md_up.so` do not link `libteec`; `libeagle_md_up.so` uses `unrd`
  CLI and `dji_update_engine` recovery paths. `dji_amt`/`dji_sec` use
  `libamt_util.so`; `amt_test_cmd`, `keyrepo_upgrade.sh`, `e3t_rpmb_inject.sh`
  and `rpmb_test.sh` are present root-test surfaces (do not run).
  `amt_util_factory` (keyrepo `update_key`/`read_version`) is present in the
  archived G2 AP tree but not in N3/G3 trees, while `keyrepo_upgrade.sh` exists
  on all three and references it.
- Representative SHA-256 (prefixes): `libamt_util.so` N3 `d1c587e9…`, G3
  `034268d6…`, G2 `b6e9057a…`; `libfw_util_ca.so` N3 `e034d4bc…`, G3
  `b35ae516…`, G2 `bd76f2f7…`; `libadsb_util.so` N3 `71278934…`, G3
  `62c9ddf3…`, G2 `75159333…`; `libsec_util.so` N3 `2e3f3615…`, G3
  `da2a43fb…`, G2 `90bec933…`; `dji_fw_verify` N3 `136476ac…`, G3 `913b32cd…`,
  G2 `ebfc692d…`.

### Comparison with the talk's four-TA set

| Talk TA | Local offline evidence | Assessment |
|---|---|---|
| **AMT** (RPMB key derivation) | `e91c…` packaged N3/G3/G2 AP; `libamt_util.so` keyrepo/UNRD/RPMB/derive-key/efuse surface; existing N3 live read returned `0xffffffff` / no keyrepo image | Analogous category and sensitive surface; code/bug parity **unverified** (TA payload encrypted, version unknown, G2 export set narrower). |
| **FW-Verify** (signature/decryption) | `09db…` packaged N3/G3/G2; live `dji_fw_verify` oracle already verified G2/N3 signed-only and `UFIE` `2805` paths | Functional match; wrapper payload encrypted offline, no TA internals recovered. |
| **NFZ** (geofence) | No TEEC client/UUID or packaged TA; userland NFZ strings only | **Not confirmed** locally; do not map userland NFZ logic to a TA. |
| **ADS-B** | `libadsb_util.so` AES-CCM TEEC client (`ad09…`) on AP + Pigeon; no `ad09…ta` in archived `/vendor/ta` | Client present; packaged TA absent from archive (built into TOS/early TA or absent — unresolved). |

Local AP stacks therefore expose **two packaged TAs + four TEEC client UUIDs**
(with ADS-B and passcode clients lacking packaged `.ta` files), which is not the
same four-TA set reported for Mini 4 Pro. O4's live-reported four TAs have no
offline tree; DT501/Eagle4 has none. The talk's TA memory-safety/oracle bug
classes were not tested and cannot be inferred from these encrypted wrappers;
no bug parity is claimed.

### Offline-complete and remaining hardware gates

- **100% offline-complete:** archived N3/G3/G2 `/vendor/ta` metadata and hashes,
  cross-build payload/wrapper identity, client UUID/command-surface map,
  comparison with the talk's four TA categories, and archive-gap identification.
- **Read-only hardware preflight still required (Gate 1):**
  - **O4 Air Unit:** rooted read-only `/vendor/ta` filenames, SHA-256 and header
    metadata plus client UUID confirmation; resolves the live-reported four-TA
    set against the talk. Reason: no O4 plaintext tree, only the encrypted `0802`
    package is archived.
  - **SDR 2 DT501 (`e4_dt501`):** read-only TEE/TA inventory; reason: no archived
    tree/package and Eagle4 is a different platform from E3T.
  - **Optional N3/G3/G2 live parity:** confirm live `/vendor/ta` hashes against
    archived trees and record `/dev/tzlog`, `teec.log` and `/data/tee` metadata
    (normal boot only). Reason: archive hashes are offline OTA/extracted-tree
    evidence; `1100`/`1300` packaged TA behavior was not live-tested. Use a
    verified backup kit (`safe_restore.py verify --complete --live`); do not send
    custom/malformed TA commands, write, or read TZASC/secure regions.
- **Later gated work (not Gate 1):**
  - **TA payload plaintext analysis (Gate 2 prerequisite):** N3/G3/G2 TA payloads
    are TBIE-encrypted; 320 candidates/1,280 tests failed and no keyrepo image
    was found. Requires lawful own-device capture or vendor cooperation, not
    blind TA probing (direct `fw_util_load`/DSP probes previously panicked OP-TEE;
    secure-region `/dev/fmem` reads reset the unit).
  - **Minimal live read-only behavior proof (Gate 3):** only after offline
    emulation of a lawfully available TA identifies a candidate class; spare
    owned unit, written stop conditions, two-person review, verified
    backup/restore, no writes/RPMB/production-key derivation/bootloader/env/
    TZASC/OTP and vendor disclosure first.
  - **Bootloader/secure-boot claims:** unchanged; require separate static
    LK/TZOS/boot-verifier analysis or sacrificial hardware for UART/JTAG/SWD/
    BootROM. Nothing here changes Secure Boot or the signed chain.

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

- **Gate 0 — offline triage:** ✅ completed for archived N3/G3/G2 trees (see
  Static Gate 0 triage above); O4 and DT501 lack archived plaintext trees and
  move to Gate 1 read-only inventory. Metadata only — do not attempt guessed-key
  TA decryption or fuzzing.
- **Gate 1 — read-only preflight:** on owned rooted hardware with a verified
  backup kit, record baseline `unrd`/slot/`EXT_CSD`; inventory live `/vendor/ta`
  hashes and, on O4/DT501, filenames/headers (closes the offline archive gap).
  Record `/dev/tzlog`, `teec.log` and normal TA session metadata. Do **not** send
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
   encrypted; Gate 0 shows N3 and G3 share encrypted TA payload bytes, G2
   differs and O4 has no offline tree.)
2. Did TEE code execution reach only the TA sandbox or also TZOS/EL3? Does
   DM-verity disablement survive reboot? (Not stated.)
3. Are the ~26 keys device-unique HUK derivatives or product-wide? This
   affects key-search expectations and cross-device impact.
4. What is DJI's fix/disclosure status? Re-check the talk page, ETH archive and
   DJI advisories when search access permits.
