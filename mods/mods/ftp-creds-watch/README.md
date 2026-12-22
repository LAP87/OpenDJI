# ftp-creds-watch

Device-side marker module paired with the host-side passive FTP credential watcher.

## Mechanism

- Logs module presence (`init`, `exit`, and unimplemented menu-register stub)
  to `/data/local/tmp/odji/ftp-creds-watch.log`.
- Does **not** inspect USB traffic, read `/etc/ftp.conf`, or store credentials
  on the goggles.
- The actual passive DUML listener lives on the host
  (`mods/host/ftp_creds_watch.py`).

## Build & preload notes

- Uses `stdio` (`fopen`/`fprintf`) for marker logging only.
- `mod.json` marks `"default": false` (`"type": "tweak"`).

## Scope & status

- **Marker only:** never writes credential material or modifies `/etc/ftp.conf`.
- **Host/device status:** `STATIC` (no standalone `test_host.sh`).
