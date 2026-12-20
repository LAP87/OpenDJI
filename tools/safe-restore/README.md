# Backup and recovery checks for Goggles N3 and G3

Version 2.1 received **offline testing only** on 20 December 2026.
The [N3 risk review](../../findings/root-and-security/n3-write-risk-review.md)
explains why no internal write qualifies as a low-risk experiment.
A verified backup establishes the bytes saved. Bootability, authenticity and
recovery after application-processor failure remain separate questions.

## Start offline

Run these commands from the repository root. The tests and simulator create
their own temporary files. None requires ADB, root, mounting or a connected device.

```sh
python3 -B -m unittest discover -s tools/safe-restore -p 'test_*.py' -v
python3 -B tools/safe-restore/safe_restore.py selftest
python3 -B tools/safe-restore/recovery_simulator.py --require-ext4
```

[The simulator](recovery_simulator.py) exercises the real backup, preflight,
restore and readback code against disposable regular files. It injects six
write interruptions, lost and corrupt readback, and a damaged backup. It
checks that the following partition stays unchanged and that a separate
restore can recover the original bytes. With e2fsprogs installed, it also
flips one allocation bit in an unmounted 8 MiB ext4 image. The damaged image
can be copied and hashed successfully. A read-only filesystem check must
detect the error. After restoring the clean image, both checks must pass.
Without `--require-ext4` missing tools produce an explicit skip.

This models file damage and short writes. It cannot reproduce flash controller
behavior, power loss, a real boot chain, dm-verity or a working rescue OS.
The simulator uses no external image paths. The separate `--map DIR` CLI
option operates on files in a directory you supply. Use disposable copies
in separate directories. A map restore can overwrite those files. The tool
refuses a destination containing a backup manifest.

## Check a saved kit

```sh
python3 tools/safe-restore/safe_restore.py verify /path/to/kit --complete
python3 tools/safe-restore/safe_restore.py verify /path/to/kit --complete-recovery
```

Both commands are local. They check every listed file's length and SHA-256,
then require the indicated coverage. Legacy kits remain readable for integrity
checks only. They lack the 2.1 record of completed work. Keep the original kit
and a second copy on separate storage. Images and metadata can contain secrets.

| Backup selection | Targets before exclusions | Required coverage |
|---|---:|---|
| Default | 15 | Selected small partitions |
| `--full` | 21 | `verify --complete-recovery` requires all non-data images |
| `--all` | 26 | `verify --complete` requires every GPT target and both boot areas |

The 24 GPT names are `gpt`, `env`, `panic`, `factory`, `cali`, `meta_raw`,
`scp`/`scp_2`, `tos`/`tos_2`, `normal`/`normal_2`, `system`/`system_2`,
`vendor`/`vendor_2`, `factory_raw`, `cali_raw1`, `cali_raw2`, `cache`,
`blackbox`, `userdata`, `upgrade` and `media`. Outside GPT, `boot0` and
`boot1` contain LK and TOS (4 MiB each on the observed unit). RPMB is excluded.

## How backup status works

- A nonempty plan starts with an atomic `last_backup.status = in_progress`
  record in `manifest.json`. Images are streamed into exclusive staging files,
  flushed, hashed and normally compared with a second source read before
  replacement. An interrupted read leaves the previous image in place.
- `complete` means all selected targets succeeded. Missing or failed inputs,
  residual staging files and interrupted runs fail verification. A request
  with no available inputs fails without replacing a previous manifest.
  Inspect the exit status of the latest command as well as the saved record.
- `--skip-mounted` excludes detected writable mounts, potentially including
  `factory` and `cali`. It can leave gaps in the 21-image set.
  `--snapshot-live` takes single reads of all five data partitions. It records
  `snapshot: true` and `stable: false`. With `--no-reread`, other images have
  `stable: null`. A successful local hash comparison says nothing about
  filesystem consistency.
- `--resume` checks saved bytes locally. Reuse appears in `last_backup.reused`.
  Live restore requires a fresh capture from one unit. Use a fresh directory
  when changing unit, scope or tool generation. The generated `RESTORE.md`
  and `SHA256SUMS` are summaries. Check the manifest and files directly.
- `verify --live` adds a source comparison and can access hardware. It skips
  snapshots and volatile calibration mirrors, and fails on read errors.
  On N3 firmware 0900, `dji_sdrs_agent` can temporarily remount vendor,
  relink the selected radio firmware and copy NVRAM to calibration storage.
  Backup waits for quiet write counters (2 s interval, 90 s budget). Files
  may still drift between checks.

## Restore policy

Both `restore` and `rehearse` use the following gates. A dry run may read
device state. An offline run requires a map. All requested targets must pass
before the first write. Each target is checked again immediately before use.

| Gate | Required evidence or refusal |
|---|---|
| G1 | Explicit nonempty selection and `--write`. Rehearsal requires `--yes` and identical current bytes on `panic` only. |
| G2 | Completed 2.1 kit, matching SHA-256 and stable second read. Refuse snapshots, writable sources and linked files. The final check and transfer share a file descriptor. |
| G3 | Manifest, image and target lengths agree. |
| G4 | Live preflight requires an explicit ADB transport ID, a fresh kit with second reads for all 21 recovery images, matching model, device, hardware, revision, firmware, serial hash and eMMC capacity. Target node, size and start sector must agree with the captured layout. |
| G5 | Only a known inactive slot is eligible. Numeric `androidboot.slot_suffix` and `slot_suffix` values must agree with each other and any supplied boot property. Unknown or conflicting evidence blocks slot targets. |
| G6 | Refuse either or both hardware boot areas. The Android slot alone cannot establish the selected hardware boot region or a usable fallback. |
| G7 | `env` holds redundant slot state. The explicit acknowledgment requirement remains. Corruption can affect both copies. |
| G8 | Only listed GPT targets are eligible. RPMB, unknown names, traversal and duplicate targets are refused. |
| G9 | Resolve the expected by-name mapping, kernel device numbers, whole disk and holder stack. Refuse read-only and writable mounts, holders and incomplete observations. |

The old active-slot, unsafe and bootloader flags cannot override these gates.
The former service fallback could not establish that it shared the checked
ADB transport. Requests using `--auto` or `--via-services` now stop without
probing for write access. The remaining direct transport may
be denied by the OS. A write error, interrupt or readback failure stops the
batch and issues **DO NOT REBOOT**. There is no automatic retry or rollback.
Earlier writes in a batch can already have completed.

Device properties and a local manifest are consistency checks. They do not
authenticate a kit. Use trusted storage with exclusive access. Mount checks
see the current namespace. There is no lock against concurrent device changes.
The CLI checks raw bytes. Only the simulator runs the ext4 check.

## Historical evidence and limits

The [12 December N3 record](../../findings/root-and-security/n3-recovery-evidence.md)
and version 2.0 at `33d27a2` cover a 26-target kit, a `panic` rehearsal
and readback of inactive `vendor` (144 MiB) and `system` (624 MiB).
That build used a different transport under enforcing SELinux. Its successful
readback cannot validate the current code. The old device required a numeric
block size and a separate sync with toybox.

The [boot-chain record](../../findings/root-and-security/lk-boot-and-slot-fallback.md#boot-chain-overview)
describes the two boot regions and the two UNR0 state copies in `env` at
offsets 0 and 0x800000. The separate [radio rescue tool](rescue_die.py)
addresses the Sparrow2 die and requires a working host processor.
No reviewed test demonstrates recovery after loss of both AP boot regions.
