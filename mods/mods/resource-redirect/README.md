# resource-redirect

Read-only libc path redirector mapping stock asset paths to custom files.

## Mechanism

- Loads `STOCK=OURS` rules once at `init()` from `ODJI_REDIRECT_CONF` (default
  `/vendor/odji/resources/redirect.conf`; trailing `/` defines a prefix rule).
- Interposes `open`, `fopen`, `access`, and `stat` (plus `*64` variants on glibc)
  using `dlsym(RTLD_NEXT, ...)`, thread-local output buffers, and a re-entrancy
  guard (`in_hook`).
- Logs redirect hits and unreadable misses to `ODJI_REDIRECT_LOG` (default
  `/data/local/tmp/odji/resource-redirect.log`, capped at `400` lines).
- Companion host helper: `mods/host/silence_audio.py` generates a silent WAV
  and redirect rules file for muting stock UI button sounds without writing to
  `/system`.

## Preload & Bionic notes

- **Must** be listed in `LD_PRELOAD` itself (`mod.json` `"preload": true`) and
  reference the **same file path** the loader scans, so `dlopen()` deduplication
  keeps a single rule table instance.
- Uses `stdio` and `dlsym`; note the Bionic API 28 preload caveats in
  [`../../README.md`](../../README.md).

## Scope & status

- **Read-only redirection:** write opens (`O_WRONLY`, `O_RDWR`, `O_TRUNC`,
  `O_APPEND`, `fopen` modes with `w`/`a`/`+`) and non-`R_OK` `access()` calls
  always pass through to stock. Missing or unreadable targets fall back to stock.
- **Host/device status:** `STATIC / HOST` (same-path dedupe behavior noted in
  source comments; no standalone `test_host.sh`).
