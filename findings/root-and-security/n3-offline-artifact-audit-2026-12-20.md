# N3 Offline Artifact Audit — 2026-12-20

Status: ⚠️ STATIC / host-verified — offline audit only; no device was contacted and no current
device state is inferred.

## Method and source boundary

The audit used the preserved 2026-12-12 N3 backup manifest and read-only `debugfs` extraction
from its ext4 images. SHA-256 digests were calculated independently on the extracted files and
on the preserved working copies. The backup manifest identifies an `e3t`/`e3t_zv300` device,
build 29024, slot suffix 2, and 26 captured partitions. The relevant image digests matched the
manifest for `system`, `system_2`, `vendor`, `vendor_2`, `boot0`, and `boot1`.

The backup contains two distinct system builds:

| Image | Build identity from `/build.prop` | Audit consequence |
|---|---|---|
| `system.img` | `e3t_zv300` build 32056, 2026-06-09 | Do not assume that addresses or TA containers from build 29024 apply here. |
| `system_2.img` | `e3t_zv300` build 29024, 2026-03-25 | Matches the preserved working copies identified below. |
| `vendor.img` | Build 32056 | Its TA containers differ from the build-29024 copies. |
| `vendor_2.img` in the full backup | Build 29024, but contains older OpenDJI mod files | Not a clean stock reference, despite its build identity. |
| Separate stock vendor kit | Build 29024; image SHA-256 `b906140b1c2c5ee283f6d3ba0675f6b3ab0c10b594282217eb7b01067ac9eedb` | Clean reference for the build-29024 vendor/TA comparison. |

The directory name of the preserved working-copy location is not treated as provenance.
Only file-level hash matches and the source image/build records below clear an artifact for
later analysis.

## Cleared N3 artifacts

All digests below are SHA-256. “Both system images” means the extracted files from build
32056 and build 29024 are byte-identical; it does not mean that the whole images are identical.

| Artifact | Bytes | SHA-256 | Verified match and use boundary |
|---|---:|---|---|
| `libamt_util.so` | 77,344 | `d1c587e9c4fa4b9e6219bc2bf8810b7956f2c47294abcfaccc1c9f0bc31a1f7a` | Preserved copy matches both N3 system images; ELF64 AArch64, Android 28. |
| `libdji_secure.so` | 438,792 | `5fb0a572e086f9c67e14a54b91610ab7c7327b6dcbf2531627fcdd92ddc5d6ca` | Preserved copy matches both N3 system images; ELF64 AArch64, Android 28. |
| `libfw_util.so` | 12,760 | `17a17ac5e334ab985685242a882959815d6d1b599fe5b46d1c581213d8b78afa` | Preserved copy matches both N3 system images. |
| `libfw_util_ca.so` | 14,208 | `e034d4bcbdc5c3ea00f22f39274334da778ea8f4750cd34c0966d32fc831453e` | Preserved copy matches both N3 system images. |
| `libteec.so` | 12,840 | `858cb17e4c135c67b2e4305ce9951956ad1fa64af46fcc84ff0f1078004f6dc8` | Preserved copy matches both N3 system images. |
| `amt_test_cmd` | 8,088 | `4021cb08ed70822d8da0e34b11285e2d8b0116102990310f27f2712794ab0494` | Preserved copy matches both N3 system images. |
| `dji_amt` | 92,920 | `aaf23eadd6531b29f41f086f312354a30f87999bfa0b624c7277e7b73500ecce` | Preserved copy matches build 29024 only; build 32056 has a different digest. |
| `dji_sec` | 104,304 | `29b9bfdbd75ae17ab9321ea8ed3f0de18853f6d6bfef4c925e25293e04ac8cc8` | Preserved copy matches build 29024 only; build 32056 has a different digest. |
| AMT TA container; ext4 filename `e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (logical TA UUID `e91c9402-64a0-470f-88e7-bf5d3c606b6a`) | 284,384 | `b60ae3409bb2a520be755f579a376bac2711a35a2e3b4f853d6a84068803b408` | Preserved `amt_ta.ta` matches the separate stock build-29024 vendor kit and the full-backup build-29024 vendor image. Build 32056 has digest `a4035194bd852fe785a410c69f5b2b5867432514680f4358b65a4544f23bc0a3`. |
| TA2 container; ext4 filename `09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (logical TA UUID `09db16c0-873b-4fed-b87e-a5d2b86293a2`) | 203,296 | `1bc92808c1edced29e4b2e3a2f796bb61c2136de8d0a8aa2250a594b3b806e6c` | Preserved `ta2.ta` matches the separate stock build-29024 vendor kit and the full-backup build-29024 vendor image. Build 32056 has digest `17768c13cdc824b99a47b322895a54a8b9a0452fcefaebb4a57b5c2d93039a48`. |

For both TA rows, the ext4 filename omits the fourth UUID hyphen; the parenthesized logical
UUID is the canonical form derived from the recorded wire bytes.

The full-backup `vendor_2.img` has image digest
`891141196c2d6747824f92b52978d64d9de9c99bf8c264a2f42f3a08cdc2c52c`, which matches its
capture manifest but differs from the clean stock kit. Its two TA files happen to match the
stock build-29024 TA files; that file-level match does not make the rest of the image clean.

## Excluded or unresolved material

- The preserved Pigeon stock copies are 32-bit ARM and have different sizes and digests from
  the N3 AArch64 files. They are excluded from N3 address-level conclusions.
- A preserved working-copy directory or filename alone is not evidence of device model,
  build, or capture date. Unmatched files remain unclassified.
- The audit establishes content identity with the archived images, not the original capture
  time of every working copy and not the state of the currently running SD-card OS experiment.
- The TA containers are still sealed/encrypted for this audit. No decryption, execution, or
  new live oracle result is claimed.
- Only the artifacts listed above are cleared by this audit. A later whole-filesystem scan must
  record its own source image, extraction method, file manifest, and coverage.

## Result for the workplan

Item 1 is complete for the listed artifacts. Static analysis may use the build-29024 TA and
binary copies, and may use the shared libraries for either build only where the identical hash
is explicitly stated. Build-32056 TA results and build-29024 TA results must remain separate.
