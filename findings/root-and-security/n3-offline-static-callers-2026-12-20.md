# N3 Offline Static Caller Analysis — 2026-12-20

Status: ⚠️ STATIC / host-verified — analysis of archived N3 images only. No device was
contacted, no TA was executed, and no runtime reachability is claimed.

## Scope and method

The analysis used the build-labelled artifacts cleared by the
[offline artifact audit](n3-offline-artifact-audit-2026-12-20.md). Both archived system
images were extracted read-only with `debugfs` and scanned with Python `pyelftools`, exact
byte-string searches, and AArch64 `objdump` disassembly.

Coverage:

- build 29024 (`system_2.img`): 1,431 extracted files, 766 ELF files;
- build 32056 (`system.img`): 1,431 extracted files, 766 ELF files;
- build 32056 vendor image: 180 files, 5 ELF files;
- clean stock build-29024 vendor image: 180 files, 5 ELF files;
- the modified full-backup `vendor_2.img` was inspected separately (205 files, 26 ELF files)
  but is not used as a clean-stock reference.

The extraction emitted ownership-changing warnings in the temporary directory; file contents
remained readable. The scan covered the extracted files listed above, not every partition,
runtime-loaded module, encrypted TA payload, or firmware image on the device. A temporary
manifest of the two system extracts contains 2,862 file records and has SHA-256
`e413ce131b93cf065c004e34f981430745cc3e2987e1634ad8c51bb2631fa302`.

## Finding 1 — `dji_amt` archived-binary caller confirmed across both builds

**[STATIC]** In both system builds, `bin/dji_amt` has an undefined dynamic symbol
`pkcs12_parse` and a direct call through its PLT at virtual address `0x10200` (PLT stub
`0x12120`). The instructions immediately before the call load the input and output path
pointers used by the archived certificate-check routine. The exact path literals and vendor source metadata are
retained in the external raw evidence rather than reproduced in this repository. The 32-byte
instruction region `0x101f0..0x1020f` is byte-identical between the two builds (SHA-256
`2553e571350a1291afe43ad7389fbe13399da72b2907f7d7909ba0c35f5b1422`). The complete `dji_amt`
binaries are **not** identical: build 29024 has SHA-256
`aaf23eadd6531b29f41f086f312354a30f87999bfa0b624c7277e7b73500ecce`, while build 32056 has
`abe692ad6c468653139f94edc42fc673e376cd0a83cff83bf872a90e4967cb0d`. Therefore the identical
call region must not be generalized to identical whole-binary behavior.

**[STATIC]** The called wrapper in `libamt_util.so` (`pkcs12_parse` at `0xa2b0`) stats and
reads the input file, invokes TA command 24 (`0x18`) with paramTypes `0xed`, and writes the
returned bytes to the caller-supplied output path through `fwrite`. The following `dji_amt`
code stats and reads that output file, calls `d2i_X509` and `X509_get_subject_name`, and
performs subject-name comparisons. This is consistent with a certificate check; it is not
evidence that the private key is returned or that the path executes during every boot.

**Relationship to earlier work:** an earlier archived analysis already recorded `dji_amt` as a
`pkcs12_parse` importer. This pass independently confirms that relationship in both complete
system images, pins the exact instruction region and arguments, and compares the two builds. It
does not change the scoped cmd-25 negative: no archived-binary caller supplying meaningful `a/b`
values was found for `https_client_sign`.

## Finding 2 — direct DJI API importers in the scanned system images

The exact DJI-symbol scan found the following direct relationships in **both** system builds;
generic OpenSSL/mbedTLS PKCS#12 and RSA symbols in unrelated libraries were excluded.

| Binary | Relationship observed |
|---|---|
| `bin/dji_amt` | Imports `pkcs12_parse`; direct call site described above. No direct import of `https_client_sign`, `https_check_private_key`, `cloud_get_device_secret`, or the keyrepo APIs was found. |
| `bin/dji_sec` | Imports `dji_keyrepo_read_pack_version`; direct call at `0x956c` through PLT `0x16e10` in both builds. The surrounding instruction at `0x9538` loads different immediates (`0x3b29` in build 29024 and `0x3e18` in build 32056), so the call address is shared but the argument/constant semantics are not assumed identical. |
| `lib64/libdji_secure.so` | Imports `pkcs12_parse`, `https_client_sign`, `https_check_private_key`, and `cloud_get_device_secret`; exports the `sec_tee_network_*` thunks. Identical SHA-256 in both builds: `5fb0a572e086f9c67e14a54b91610ab7c7327b6dcbf2531627fcdd92ddc5d6ca`. |
| `lib64/libamt_util.so` | Exports the corresponding wrappers, including `pkcs12_parse` `0xa2b0`, `https_client_sign` `0xa650`, `https_check_private_key` `0xa850`, and `cloud_get_device_secret` `0xcb60`. Identical SHA-256 in both builds: `d1c587e9c4fa4b9e6219bc2bf8810b7956f2c47294abcfaccc1c9f0bc31a1f7a`. |

No other direct importer of the exact DJI signing/secret/keyrepo symbol set was found in the
scanned system ELF files. No matching target strings were found in the clean vendor extracts.
This is a **scoped negative**, not proof that indirect `dlopen`/`dlsym` users, statically
linked callers, other partitions, or encrypted TA code do not exist.

## Finding 3 — what the wrappers do and do not establish

**[STATIC] cmd 25 `https_client_sign`:** the wrapper saves its first two integer arguments,
copies the caller's data into a TA shared-memory input, allocates a 256-byte output, sets
paramTypes `0x1ed`, invokes TA command `0x19`, and stores the two saved integers adjacent in
the value-parameter area at `0xa7b4`. Thus `a` and `b` are forwarded to the TA; the wrapper
does not derive a key or signature in normal world. Their semantic meaning remains unknown
without TA internals or a valid archived-binary caller that supplies meaningful values.

**[STATIC] cmd 48 `cloud_get_device_secret`:** the wrapper accepts a caller-controlled integer
type, allocates two output shared-memory regions, sets paramTypes `0xee1`, invokes TA command
`0x30`, and copies the returned buffers to the caller. It does not compute a hash, HMAC, AES
operation, timestamp, or other derivation in normal world. Any key use or derivation is not
visible in this wrapper; it may be inside the TA or in an unobserved caller, and pure random
generation has not been ruled out by this static analysis.

**[STATIC] certificate parse thunk:** `sec_tee_network_cert_parse` at `0x20c50` accepts only
selector/value `1`, shifts the remaining arguments, and branches to `pkcs12_parse`; other
values return `-1`. `sec_tee_network_rsa_sign` at `0x20c70` similarly gates on `1` before
branching to `https_client_sign`. `sec_tee_network_get_device_secret` at `0x20d20` branches
directly to `cloud_get_device_secret`. These are static call-chain facts, not live reachability
results.

## Remaining unknowns and next offline/handoff tests

1. Resolve the encrypted TA internals or obtain a legitimate provisioned reference to determine
   cmd-25 `a/b` semantics and cmd-48 derivation inputs. Do not infer them from wrapper names.
2. Map the callers of the archived certificate-check routine and its runtime triggers offline;
   determine whether the normal archived-binary path explains the previously observed cmd-24
   “priming” state change. That causal link is currently a **HYPOTHESIS**, not a finding.
3. Resolve the different `dji_sec` immediate at `0x9538` before treating the keyrepo request
   layout as identical across builds; the call address itself was checked in both builds.
4. After explicit hardware handoff, use read-only runtime tracing/logging to establish whether
   the identified archived-binary paths execute. No such runtime test was performed here.

## Evidence handling

The raw extracted files, disassembly, and manifest remain outside the repository in the
offline analysis workspace. Repository documentation contains only hashes, addresses, symbol
names, and scoped conclusions; no vendor binary, vendor string literal, device serial, private
address, or raw credential is added here.
