# Integra upgrade-walk (ZV901): unauthenticated USB-driven firmware-update ceremony

| | |
|---|---|
| **Model** | DJI Goggles Integra (`ZV901`, E3T SoC) |
| **Build** | `fw 01.11` (components also present on 01.10-era builds) |
| **Date** | 2026-12 |
| **Surface** | USB interface 4, vendor bulk EP `0x04`/`0x85` (DUML) |
| **Method** | Live wire session (FileTrans + upgrade-service verbs) with frame-level JSONL capture |
| **Status** | ✅ live (own device, fw 01.11); not yet repeated on a second unit |

Related: N3 root (`dji_blackbox` `19/31` RCE) and G3 root (`07/60..65`) use the
same DUML transport on sibling E3T platforms; this documents the Integra's
upgrade-service surface. See `tools/duml/` for the shared DUML framing code.

## Summary

The goggles expose two unauthenticated USB control surfaces:

1. **FileTrans** (DUML `cmd_set 0x00, cmd_id 0x2A`, host `0xBC`) — a
   file-push channel with no authentication, pairing or user
   interaction. Pushed files land in `/blackbox/upgrade/<name>`.
2. **Upgrade-service verbs** (host `0xBC`, `cmd_set 0x00`,
   cids `0x83`/`0x84`/`0x85`) — enter / negotiate / finish controls for
   the built-in firmware-update service (`dji_upgrade`).

Combining them, a plain USB cable makes the device run its complete,
genuine update ceremony on files the host placed: signature verify →
XML config parse → per-module version compare → `UPGRADE SUCCESS!` →
idle. **LIVE**: full ceremony driven end-to-end from the host.

## Protocol notes

DUML framing (interface 4, bulk EP `0x04` OUT / `0x85` IN):

    55 | len_lo len_hi | 0x04 | crc8 | src dst seq_lo seq_hi ack
       | cmd_set cmd_id | payload | crc16_lo crc16_hi

crc8: poly `0x8C` reflected, init `0x77`. crc16: poly `0x8408`
reflected, init `0x3692`. Host frames use src `0x2A`, cmd_set `0x00`.

**FileTrans (no session needed).** dst `0xBC`:

    op1 announce: [01][size LE32][name_len][name][00][01][01]
    op4 data:     [04][index LE32][chunk <= 980 B]
    op3 checksum: [03][md5 16B]

Push names are flat only (device rejects `/`, `..`, absolute paths).

**Update session.** dst `0xBC`, one verb per stage:

    enter     0x83 payload [04]        → [00][07 00][01]
    negotiate 0x84, 13 bytes: [tag u8][img_size LE32][store LE32=0]
              [cap 00 08][pad 00][type 02]  → ack [00]
    finish    0x85: [md5 16B][01][peer path "blackbox/upgrade/<name>\0"]
              → ack [06], then the external thread starts

Cadence matters: one negotiate, one data burst, a byte-identical
negotiate replay as a state-stability gate, then a single finish.

## What the device does with the files

On finish with the storage-package class (type 2), the service copies
the pushed archive and unzips it into `signimgs/` — then a cleanup
stage wipes `signimgs/*` and moves in only `.sig` files from the folder
root. Consequently only files pushed individually through FileTrans
survive into the parse stage; archive contents never do (**LIVE**;
this was the failure mode of naive runs).

The parse stage locates the first `*.cfg.sig` in `signimgs/`, runs it
through the signature verifier (`dji_fw_verify`), converts the verified
XML into the working config (`temp_0000.xml`), parses module rows,
resolves module files (from `signimgs/` and
`/blackbox/upgrade/backup/`), compares versions, and — with a
version-matching stock config — finishes with `UPGRADE SUCCESS!` and
publishes status 5 to registered peers.

## Observations and limits

| Observation | Evidence | Notes |
|---|---|---|
| FileTrans accepts pushes with no authentication | LIVE (fw 01.10 and 01.11) | No pairing, no handshake |
| Full update ceremony drivable from host | LIVE (fw 01.11) | With a version-matching stock signed config |
| `signimgs/` wipe keeps only root-level `.sig` files | LIVE | Archive entries never reach parse |
| Config container fully authenticated (IM*H v2, RSA-3072) | LIVE | Every byte of the declared region |
| Forged config rejected | LIVE | Key-name lookup is name-based in the verifier (`0xffff0006`); no public key matches; byte flips fail (`0xfffffff3`), envelope damage fails (`0xffff0007`) |
| ZIP-slip at extraction | LIVE (closed on 01.11) | Marker entries with `../` produced no `/data` escape; busybox 1.26.2 sanitized the names and the mv-wipe clears `signimgs/` ~1 s later |
| Verification failure deletes files under `/data` | LIVE | Automated janitor incl. settings databases and community root markers; targeted DoS primitive |
| Escalation to code execution | ❌ closed under stated conditions | Healthy RSA-3072 config signature; remaining avenue: a bug in the verifier itself |

## Reproducing

A self-contained walker ([`tools/integra-walk/integra_walk.py`](../../tools/integra-walk/integra_walk.py), pyusb + libusb0 on Windows) drives the live session.
The flow itself is short:
`preflight` (passive RX census) then the walk above. Success is visible
on-device in `/blackbox/system/upgrade.log` (`dji_fw_verify ... success`
→ parse → `UPGRADE SUCCESS!`); JSONL logs record every wire frame.

Practical notes: the stock signed config is **not** redistributed and
is not extractable from DJI's downloadable firmware packages (the
goggle module is encrypted there) — obtain it from the device itself
(root ADB pull, or reconstruct from a capture of the device's own OTA
push). `0x83` payload `04` starts a
session (it is not a status query). A refused session self-heals after
a goggle reboot; upgrade-state tags persist across reboots.

## Safety

Research use on your own device only. No firmware/partition flashing:
no flash writes, no `/system` writes, no eFuse/OTP access, and nothing
is flashed when all module versions already match. The walk does write
files under `/blackbox/upgrade/` and drives the stock upgrade service;
a verification failure triggers an automated cleanup that deletes files
under `/data` (including settings databases, community root markers and
`/data/enable_uvc`, which removes root ADB at next boot on rooted
units) — a targeted DoS primitive in its own right, and the reason a
walker should verify the cfg version against the device build before
entering.

## Failure-janitor scope and extraction bounds (live-measured, 2026-12-24)

Both bounds were measured on a rooted unit in two walk cycles (verify-fail
cycle with a single-bit-flipped cfg; legal success cycle with a marker
zip), read-only apart from the walk itself:

### The verify-failure janitor (`upgrade_abnormal_handle_no_space`)

Fires ~5 s after the cfg signature check fails, regardless of the
specific failure code (observed on both `0xfffffff3` crypto and
`0xffff0007` envelope classes). It is a **recursive, multi-pass walk of
`/data`**: it re-lists the tree repeatedly (~5 s total, six-plus passes)
and `rmfile`s files one by one, running as root (root-owned 0600 files
such as `dcs.db` delete with SUCCESS — uid does not bound it).

Measured delete set (38 distinct paths): settings databases
(`ms_setting.json`, `media_file2_setting.json`,
`media_storage_usr_setting_conf.json`, `volume.json`, `nfz.db`,
`dcs.db`, `geo_sense_db.bin`), power-manager state
(`dji_sdrs_agent_pm_{data,hash,recovery}.txt`,
`sysmode_pm_{data,hash,recovery}.txt`), `persistent_properties`,
`misc/logd/event-log-tags`, `anr`, `clear_log`, `export/*`,
`image_loader`, `local/tmp`, `media`, `ota`, `sysmode`, `tee`, and
**`/data/enable_uvc`** (explicit `rmfile ... SUCCESS`).

Measured survivors: `/data/upgrade/*` (outside `unsignimgs`),
`/data/dji/time_record`, `disp_fifo`, `history`, `us.db`/`us_uav.db` —
the sweep stops with an implicit exemption shape rather than wiping the
whole tree. The failure terminal writes terminal tags
(`finish_failure`), so the next boot is clean; a single failed cycle
does not reboot the device, leaving a window to re-touch
`/data/enable_uvc` over ADB before any reboot (0 B suffices).

### The extraction bound (zip-slip)

The storage-path `busybox unzip -o <tmp> -d <base>/signimgs/` runs
(cmd success logged), but the mv stage clears `signimgs/*` ~1 s later
(the clear-order mechanism documented above), so extracted entries
never survive to parse. Entry names containing `..` components are
sanitized by busybox 1.26.2 — no `/data` escape appears at any census
point, re-confirming on `01.11` that the traversal class is closed.
Because the service deletes root-owned files elsewhere, uid/SELinux is
not a bound on extraction; the observed bound is the busybox `..` name
sanitizer, and the mv-wipe clears `signimgs/` before parse.
