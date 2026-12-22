# memfd-probe

Syscall-only diagnostic mod probing `memfd_create`, `dlopen` on memfd, and userspace ELF64 loading.

## Mechanism

Runs three diagnostic probes during `init()` and writes key-value results to
`ODJI_PROBE_LOG` (default `/data/dji/odji_memfd_probe.log`) using
`ODJI_PAYLOAD_PATH` (default `/data/dji/odji_payload.so`):

1. **T4 (`memfd_create` label):** copies the payload into an anonymous memfd and
   logs `readlink` and `security.selinux` via `fgetxattr`.
2. **T1b (`dlopen` on memfd):** attempts `dlopen("/proc/self/fd/N")` and, on
   Android, `android_dlopen_ext` with `ANDROID_DLEXT_USE_LIBRARY_FD`.
3. **T3(2) (userspace ELF64 loader, compile-time gated):** when built with
   `ODJI_HAVE_ELF_LOADER`, calls `odji_elf_load_file()` from
   `mods/loader/elf_loader.h`, resolves `odji_mod_entry`, and calls `init()` if
   the API version matches. The historical `elf_loader.c/.h` is absent from the
   tree, so default builds omit this probe and keep T4/T1b intact.

## Preload & Bionic notes

- **Syscall-only:** avoids `stdio`, `pthread`, `dirent`, and heap allocations
  (safe under Bionic API 28 preload constraints).
- Unloads the mapped ELF payload on `exit()`.

## Scope & status

- **Diagnostic only:** reads the configured payload and appends a log file.
- **Host/device status:** `STATIC` (no standalone `test_host.sh` and no `mod.json`).
