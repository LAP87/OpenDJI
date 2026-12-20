# N3 write risk and recovery evidence

19 December 2026 · ZV300 / e3t · 01.00.0900 build 29024 · offline review.
No N3 operation was issued. The register is split across worktrees.
This assessment uses the H1–H13 register and R5/R8/R9 reports at
`7bac1f4`, the H14 variant at `ea41758`, the SD experiment at
`fb87851`, and the [recovery record](n3-recovery-evidence.md).
None of these observations certifies a different unit or firmware.

**Decision.** No internal raw write or undocumented state-changing
command in the register qualifies as a low-risk experiment on this unit.
No reviewed operation is proven to brick every N3 on every invocation.
An irreversible change to one bit, a lost entitlement, a recoverable USB
disconnect and permanent loss of boot are different failure classes.

## What to test

| Scope | Assessment | Evidence and limits |
|---|---|---|
| Disposable copies on a host, synthetic RAM fixtures | Preferred | No N3 state at risk. Exercise corrupt input, interrupted replacement and rollback here. |
| New ordinary files on a spare, non-boot microSD | Low device risk under exclusive access | One [file round trip](n3-recovery-evidence.md#media-experiment) survived a clean remount. Excludes active SD-OS media, partition tables, existing recordings, simultaneous host/device writes and power loss. |
| H5, H7, H9, H13 · USB, services, pending secure calls and shared hardware | Defer | USB sessions have returned on a running OS. Service recovery is unverified. A reboot coincided with pending work. Losing the only control path can turn a temporary fault into an inaccessible device. |
| H11, H14 · bulk commands and logging | Avoid broad tests | One branch called the sweep clean. The later R8/R9 review identified a logging side effect. Missing logs cannot exclude other changes. |
| H6, H12 · factory modes and RF settings | Outside low-risk storage testing | Persistence and secondary effects are not established. RF transmission also has separate operational and regulatory consequences. |
| H3, H10 · licensing, identity, activation, credentials and security configuration | Do not experiment on the working unit | Potential loss of functionality or service access. No demonstrated local reversal. No evidence that every change prevents boot. |
| H4 · internal files, mounted volumes, inactive images and slot selection | High risk | An earlier controlled restoration and inactive image readback demonstrate limited successes. Corruption can remove fallback, change the booted firmware or leave a boot loop. An inactive slot is not disposable. |
| H4 · both boot regions, both boot-state copies, partition layout, unique calibration | Critical | Losing all boot paths can leave no demonstrated software recovery. Losing unique calibration may permanently impair functions even if Android still boots. |
| H1, H2 · protected storage and rollback state | Critical | Treat changes as potentially one-way. An accepted rollback floor can exclude existing images. A general data write, key provisioning and a counter increment have different semantics. A saved partition set does not establish restoration of any of them. |
| H8 · confirmed OTP programming | Irreversible state change | A successfully programmed one-time bit cannot be reset by restoring a partition. A handler name alone does not demonstrate a fuse was programmed or determine the effect on boot. |

## Why the recovery threshold is unmet

- The saved kit passed host integrity checks for 26 targets. Five live
  snapshots can be inconsistent. A readback of an inactive image tests
  transport. No end-to-end recovery from failed application-processor
  boot was found. Radio subsystem recovery requires a working host.
- The SD branch records a restored vendor configuration and a later
  normal boot. It also distinguishes card deployment and a load-only
  test from booting a rescue OS after boot failure. It does not show
  that an SD card can take over if early internal boot fails.
- The R5 snapshot reports slot 2 running and a different firmware
  generation staged in slot 1. Treat those observations as historical.
  A fallback may boot but lose the management path. Android's generic
  [A/B model](https://source.android.com/docs/core/ota/ab) distinguishes
  active, bootable and successful states. Device-specific behavior still
  needs independent evidence.
- [Linux eMMC documentation](https://docs.kernel.org/next/driver-api/mmc/mmc-dev-parts.html)
  explains why boot areas are protected by default. [OP-TEE storage documentation](https://optee.readthedocs.io/en/4.1.0/architecture/secure_storage.html)
  describes one-time RPMB key programming. These are platform properties,
  not proof that a particular N3 interface programs a key or a fuse.

## Restore-tool audit

The original audit used version 2.0 at `9788f53`, matching the tool reviewed in R5. The following findings are
reasons to stop before internal writes.

| Guard | Offline result | Required safety property |
|---|---|---|
| G4 | Checks presence and length. Matching dimensions do not prove model or unit identity. | Require independent identity and backup provenance. |
| G5 | With recorded command-line format `androidboot.slot_suffix=2`, the parser returned `unknown`. Its active-slot check skips that result. | Refuse unknown or conflicting slot evidence. |
| G6 | No enforced mutual exclusion between the two hardware boot regions in a request. | Preserve an independently verified boot path. |
| G9 | The captured system and vendor mounts were read-only. In a separate mock with those device aliases marked read-write, the exact string comparison missed both. | Resolve aliases and backing devices. Refuse ambiguous or mounted targets. |

G5 and G9 were reproduced by executing just the two parsing methods
against in-memory strings, with no transport or write functions.
G4 and G6 are source observations. The 19 December review left the tool unchanged.
Until these checks and an independent recovery route are verified, a
passing preflight cannot establish that an internal write is safe.

## Offline follow-up on 20 December 2026

The [2.1 policy and commands](../../tools/safe-restore/README.md) apply to
the current checkout. The baseline was `9788f53`. No N3, Orange Pi, ADB
session or live storage was used. The recorded N3 example remains
ZV300 / E3T, firmware 01.00.0900, build 29024.

| Work | Offline result |
|---|---|
| SAFE-01 | Both kernel slot spellings were replayed with numeric values. Missing, malformed and conflicting inputs stopped slot writes. Legacy flags could not bypass this decision. |
| SAFE-02 | Mocked kernel device numbers, by-name links, direct vendor nodes, nested device-mapper holders, model and serial mismatches, and unavailable observations exercised G4 and G9. G6 now refuses either boot region. The previous fallback transport and automatic rewrite on failed readback were retired. |
| SAFE-03 | Restored the [16 original host tests](../../tools/safe-restore/test_backup_integrity.py) and media helper from `1c9fd0a`. The baseline had 11 failures and 2 errors. All 16 now pass. Local size and hash verification passed again for the 26-image 2.0 kit. Its manifest did not change. |
| SAFE-04 | [Fault injection](../../tools/safe-restore/recovery_simulator.py) stopped six interrupted writes, including a failure after the final byte. Each separately initiated restore recovered the original bytes. Lost or damaged readback stopped the batch before the second target. A damaged backup failed preflight. |

The ext4 case flipped one allocation bit in an unmounted 8 MiB host image.
A fresh backup of that damaged filesystem passed byte verification.
Read-only `e2fsck` reported uncorrected errors. Restoring the original image
recovered the saved digest and passed the filesystem check. This demonstrates
the difference between byte integrity and filesystem integrity. No evidence
here establishes bootability, device-wide mount visibility, protection against
concurrent writers or recovery after a real power cut.
