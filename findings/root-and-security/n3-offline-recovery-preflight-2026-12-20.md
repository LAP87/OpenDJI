# N3 Offline Recovery Preflight — 2026-12-20

Status: ⚠️ STATIC / host-verified — offline checks only. No live restore, slot switch,
bootloader write, reboot, or device comparison was performed.

## Verified results

The following commands were run from the assigned worktree against preserved files. No
`--live` flag was used.

| Check | Result | Meaning and limit |
|---|---|---|
| `safe_restore.py verify <full-backup> --complete` | **PASS**, rc=0; all 26 targets present and every image hash/size matched its manifest | Proves local integrity and completeness of the preserved kit, not current device state or restorability. RW data images remain marked as snapshots, not byte-consistent filesystem captures. |
| `safe_restore.py verify <stock-vendor-kit>` | **PASS**, rc=0; `vendor_2` matched | Proves the separate clean stock vendor image matches its own manifest. It does not prove that the full-backup `vendor_2.img` is clean. |
| `env -i PATH=/usr/bin:/bin HOME=/tmp /usr/bin/python3.14 tools/safe-restore/safe_restore.py selftest` | **PASS**, rc=0 | Exercised synthetic backup/verify/restore/rehearse flows and gates G1, G2, G3, G5, G6, G7 and G8, plus `--complete`. All writes were to temporary files standing in for block devices. |

The first two selftest invocations failed before the gate tests because the desktop AppImage
environment caused child processes to launch AppImageLauncher instead of Python. The clean
environment above resolved that host issue; the final passing result is the one recorded here.
The failed logs are preserved alongside the passing log for provenance.

Evidence copies are preserved in the existing offline evidence archive under
`n3-oracles-20261219/offline-20261220/`, including the verification logs, selftest logs,
system-file manifest and disassembly used by the static caller analysis.

## Recovery test cards for the later authorized live phase

These are **plans, not executed tests**. Each card requires the operator's explicit hardware
handoff, a current backup, the hazard review in
[n3-operational-hazards.md](n3-operational-hazards.md), and a named rollback/abort criterion.
No card authorizes RPMB, efuse, anti-rollback, license, or other irreversible operations.

| ID | Objective and target | Required preconditions | Evidence required to pass | Abort / rollback criterion |
|---|---|---|---|---|
| RC-01 | Re-establish a known recovery transport on the exact firmware to be tested | Current full backup verified; device identity/build recorded; existing RCE/re-entry path checked read-only | Documented transport, root/domain, USB state and repeatable re-entry after a controlled transport loss | Stop if the only known transport is unavailable or if firmware 1000+ is assumed to support the firmware-0900 `19/31` path |
| RC-02 | Verify config-file restore without touching boot partitions | Byte-exact backups of each target; file ownership/mode/xattr record; signed-config limitation understood | Restored file hash and metadata match; service reads the expected valid configuration; signed file remains byte-exact | Stop on hash/metadata mismatch or any signature verification failure; restore the original bytes before further testing |
| RC-03 | Rehearse an inactive-slot `system`/`vendor` restore | RC-01 pass; target confirmed inactive by two independent reads; G1–G9 evaluated; power and serial/USB capture ready | Write readback SHA-256 matches the selected image; device remains bootable; logs and slot state preserved | Do not reboot on mismatch; restore the original inactive image and keep the active slot untouched |
| RC-04 | Exercise a controlled A/B slot switch and switch back | RC-03 pass; both slots known bootable; env and `EXT_CSD[179]` values captured; fallback transport proven | Requested slot becomes active, expected build boots, user-facing function works, and switch-back succeeds | Abort on unexpected slot/env state, bootloop, or loss of both transport and display; use the proven fallback rather than writing env blindly |
| RC-05 | Test one boot0/boot1 repair lane only | Explicit owner approval for bootloader-class write; one known-good alternate copy; G6 and force-ro handling reviewed; RC-04 fallback available | Selected copy restores and reads back exactly; alternate copy remains unchanged; controlled boot succeeds | Never touch both copies in one test. Stop on readback mismatch, force-ro failure, or loss of the alternate copy |
| RC-06 | Test env/UNR0 recovery behavior | Dual-copy layout and generation rules verified offline; backup of both copies; explicit G7 approval | Corrupt/test copy is rejected or repaired as predicted; valid generation wins; slot state remains coherent | Stop if both copies could be affected or generation interpretation is uncertain; restore the preserved env bytes |
| RC-07 | Establish firmware-1000+ recovery transport | Exact build identified; firmware-0900 RCE closure confirmed for that build; candidate `odji_patch_bl.c` or other transport reviewed statically | A repeatable, read-back-verified transport exists before any write test; failure does not remove the existing recovery lane | If no independent transport is proven, mark firmware 1000+ write testing **blocked**, not safe |
| RC-08 | Define true-brick escalation | Both-boot-copy failure, bad env copies and RPMB scenarios documented separately | Operator-approved external recovery procedure exists, or the scenario is explicitly recorded as unrecoverable with current knowledge | Do not improvise RPMB/efuse writes or repeated bootloader writes; preserve the device for external recovery |

## Offline gaps that remain

- Local hash verification cannot detect that a backup was taken from the wrong device, an
  inconsistent live filesystem, or a later-modified source.
- The selftest proves software gates against synthetic files, not SELinux, USB transport,
  eMMC force-ro behavior, slot semantics, or boot outcomes on hardware.
- No live evidence currently closes the boot-chain lane, config restore automation, or the
  firmware-1000+ transport gap.
- The full-backup `vendor_2.img` contains older mods. Use the separate clean stock kit when a
  stock reference is required, and record which image any future test selects.
