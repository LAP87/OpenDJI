# N3 remaining coverage tracks and open research queue

[N3 coverage roadmap](n3-coverage-roadmap.md) · [SDR baseline §13](../sdr/n3-sdr-baseline.md#13-n3-1300-sdr-parity-daemon-ab-poolgate-cadence-and-privileged-metrics-live-2026-12-25) · [Phase 6 targets](../root-and-security/phase6-offline-targets.md) · [TEE/bootloader context](../root-and-security/tee-and-bootloader-external.md)

| Field | Value |
|---|---|
| Scope | Remaining open tracks after the 2026-12-25 N3 `1300` SDR parity, active power-table and SELinux validation: bootloader/TEE research, N3 `1100`, N3 `0900` decision, analog video, M7 D-cache, TX/POC 2.3, persistence/OS/mods and cross-device gaps |
| Date | 2026-12-25 |
| Method | **STATIC/HOST** read-only audits of the repository, local plaintext/evidence archives and one public talk source; no device/adb access or new live experiments in this audit. Eight research drafts were archived outside the repository under `/home/lenny/.opendji-safe/n3-tracks-20261225/` with `SHA256SUMS.txt` |
| Limits | Proposed experiments below require owned hardware, fresh verified backups and explicit approval where they touch partitions, `/vendor`, RF/TX, kexec or external hardware. No exploit instructions or RF radiation are included |

## 1. Bootloader / TrustZone / TEE

The Black Alps 2026 talk is **TEE TA exploitation, not a bootloader unlock**:
the target is a DJI Mini 4 Pro (E3T main controller, E1E flight controller,
Sparrow 2); the reported chain reaches a `dji_services` shell, runtime SELinux
bypass and an AMT/key-management TA (heap oracle → R/W/canary/ROP → `derive_key`
and ~26 main-controller keys, RPMB/UNRD/TBIE/IMAH primitives). The final slide
keeps **Secure Boot green** and the talk claims no BootROM/eFuse/TZASC/TZOS/EL3
or signing bypass. Full context, retrieval limits, local applicability map and
the safe research gates are in
[TEE research and bootloader-unlock context](../root-and-security/tee-and-bootloader-external.md).

**Local status:** N3 `0900`/`1000`/`1300` and G3 roots are normal-world only;
the AP chain remains signed/encrypted (PRAK/TBIE + inner eFuse layer, A/B LK,
L2/RPMB anti-rollback). N3 has `djita` (fw_util) and `teeta` (keyrepo/AMT)
TAs; O4 has four TAs and is the closest architectural match. A bootloader
unlock still requires breaking the signing root or controlling above the TA
sandbox, not only TA code execution.

## 2. N3 `1100` (build `35808`) — offline-ready, live pending

Verified **STATIC** from the decrypted OTA/prep artifacts:

- plaintext OTA 223,250,405 B, MD5 `db2407541af51501c5704a9d31290174`; same
  file set as `1000` (88 changed system / 42 vendor files, no adds);
- `kheaders.ko` `fcfc81ac…` vermagic `ab35808`; `ab35808` modules
  `82114b5d…`/`4f6efb9e…`; 4 MiB image `ad8bfff5…`; update-binary image
  `3b15dbca…`;
- `dji_config_store`, `sys_perf_monitor` (`85bd05f0…`),
  `sys_perf_common.conf`, `init.e3t.rc` and compared SELinux policy files are
  byte-identical to `1000`/`1300`; `dji_fw_verify`/update stack matches
  `1000`/`1300`; `dji_blackbox` changed and retains the whitelist (so `19/31`
  is expected closed but was not live-tested on `1100`);
- `1100` bootarea/radio containers/TAs all differ from `1000`/`1300`; no
  `1100` plaintext AP/L1C/L1C2 dump or packaged-TA live test exists;
- static vendor `pwr.bin` payloads: default `02d8971c…`, A `00329298…`, B
  `b7032c1c…` (`wa520`); live `1100` active block is untested.

**Slot/update safety:** the updater writes the inactive slot (`mirror/*_2`
binds the other slot relative to `by-name`), so from slot 2/`1300` it writes
slot 1/`1100` + boot0 while preserving `1300` fallback. `manualupdate1100.sh`
(currently outside the repo) has blockers before any flash: its guard compares
canonicalized `mmcblk0p13/14` paths against literal `by-name` paths; it checks
only `system_2`; a mount failure exits after overwriting `panic` without
restoring it; updater failure leaves `force_ro=0`; it lacks a device OTA
SHA-256 check; and it does not pre-mark target `successful=0`.

**Static gaps:** `1100` real-`kheaders.ko` cred/module probe, script fixes with
host tests, `1100` plaintext AP/L1C/L1C2/LK parity, packaged-TA behavior and
live `19/31`. **Live gaps:** stock `1100` boot/DCS root/`n3_selinux`
`status`/`enable`/`disable`/`restore`, flash with preserved fallback, strict
SDR bring-up/parity/pwr checks. The target profile is defined with
`ab35808`/`sys_perf`, but `live_selinux_tool` is set **false** until the live
validation is closed (matching the `n3_selinux.py` docstring and
[Phase 6 §12](../root-and-security/phase6-offline-targets.md#12-n3-1100-preparation-offline-2026-12-24-live-pending-charge)).

Staged live checklist: preflight and fresh `env`/`boot0`/`boot1`/`panic`/
`vendor` backups; verify fallback `1/1/1`, `boot.mode=none`, counters 0,
`PARTITION_CONFIG`; fix the update script and flash/verify build `35808`; DCS
root; `n3_selinux` full toggle/restore; LK plaintext dump and strict SDR/pwr
checks; cleanup, slot rollback and evidence archive.

## 3. N3 `0900` — no reflash required for current coverage

The 2026-12-24 `1300` OTA overwrote the old `0900` slot 2; slot 1 is now the
`1000` fallback. Reaching `0900` again would displace a fallback (or `1300`)
and needs a downgrade/restore. Family-level SDR/root/permissive goals are
covered by `1000`/`1300` (shared AP/L1C/L1C2 plaintext); remaining
`0900`-only items are:

| Item | `0900` status | `1000`/`1300` or shared | Verdict |
|---|---|---|---|
| Controlled daemon async A/B + stall root cause | One 8 s async snapshot; separate async session stalled at next sync command; no matched pair | `1000` paired arms + forced toggles clean; `1300` four arms + 4→7→28→31 clean | Optional; only if `0900` users/stall recur |
| Hold/gain/DC layout parity | Older `0900` L1C2 `l1c_seg1.bin`; hook fails closed | `1000`/`1300` layout live-validated (hold exact; checked gain/DC restore) | Optional after offline derivation |
| D-cache live A/B | `0900` target eligible statically; never run live | Quiet window CONFIRMED `1000`/`1300`; AP MPU audit below | Optional for `0900`; audit `1000`/`1300` |
| Active `pwr` payload check | Static 4 payloads; active block never read live | `1300` active block 0 selection/read/write/restore live | Optional; no RF/TX gain |
| Widened live route / fine cadence / `19/31` | Bench/coarse only; `19/31` open | `1000`/`1300` widened route and 510–518 ms cadence; `19/31` closed on `1000` | Unnecessary |

The earlier `n3-open-20261223` `0900` retry was overlapped by another session
and is weak corroboration only; `1000`/`1300` datasets are clean (the transient
Tinkerglass `sys_perf` test near the end of `1300` only touched tail metrics).
Revisit `0900` only for an explicit `0900` support/regression requirement or
old-baseline SD-OS work; a minimal checklist is in the archived
`n3-0900-gaps.md` draft.

## 4. Analog video — remaining gaps after 1300 parity

`1300` parity closes radio/transport only (strict bring-up, quiet window,
hold/gain/DC, quiet-ring streaming, widened route, host16 arms with zero
stalls, 510–518 ms cadence); it is **not** field-delivery or panel acceptance
(some arms had `cvbs=0`).

| Priority | Gap | Missing live/host evidence | Acceptance gate |
|---|---|---|---|
| **P0** | **N3-01H** three missing fields at synthetic DMA boundaries | Per-boundary qualification reason, predicted/actual rows, staged-line drops, parity; explain/recover the 3 fields while keeping the unknown-gap control at 56 | Host/QEMU only; no phase carry without source-continuity evidence |
| **P0** | Field-deadline drops and per-field delivery with a real analog VTX | Daemon per-field trace (source ID, V-sync sample time, decode/publish, rows actual/interp/held/blank, drop reason), common clock, moving counter source; compare host16 widened/unwidened, host8, ap8 | 5–10 min per condition: unique published field per source field, zero unexplained misses, p50/p95/p99 lag and longest gap |
| **P0** | Moving-video panel acceptance | `sdr-view` cadence log + optical/high-speed camera or validated scanout-ID trace; source ID → publish → panel change | 30 min/condition: unique presented fields, source gaps, repeats, freeze, latency, thermal/throttling |
| **P1** | N3-02 simultaneous independent 4 lanes | Per-lane counters/timestamps, verified IQ8×4 layout, selective shielding; local live data show only pair `0x0c` | Four independently responsive lanes before fusion; compare single/pair/quad on same samples |
| **P1** | `1403` GFSK SPI vs ~507 ms L1C2 cycle | Same-run passive SPI trace + `gate-scan`/slot counters; external 2.4 GHz analyzer with power-off control and GPIO99 blink only (never GPIO96) | Null result acceptable; no `1403` writes without approval |
| **P1** | Battery-pack telemetry + cross-state thermal/voltage | Read-only `dji_charger` IPC/DUML probe (no I2C/sysfs battery fds found); map voltage rails; sample idle/analog/digital with raw units/age | Source/units identified, missing-data behavior preserved, ≥10 min/state |
| **P1** | DVR raw codec ABI, BackgroundRecord, analog DVR | Userspace ioctl logger on `e3t_h264_testenc`; BackgroundRecord live landing (eMMC wear approval); RecordStreamSink; integrated analog DVR from demod tap to microSD | Byte-exact ABI offsets; 10-min recording with gaps/repeats reported, sustained storage, no throttle |
| **P2** | Display/link latency | Optical/high-speed measurement stock vs `pc-display` vs `sdr-view`; passive VSync probe | p50/p95/p99 + jitter; no active panel writes without rollback |
| **P2** | M7 D-cache + POC 1.1/1.2 demod core | D-cache live A/B after MPU audit; M7 demod hook/cycles/sample | Cached ≥ uncached without corruption, exact restore; modest ap8 gain, not realtime |

## 5. M7 D-cache on N3 `1000`/`1300`

**STATIC audit:** N3 `1000` and `1300` AP plaintext are byte-identical
(md5 `7496ace034dd2190b26c8501306b7697`). The stock AP 12-entry MPU table at
VA `0x37570` (file offset `0x37170`) is byte-identical to the N3 `0900`
table at VA `0x46f00` (file offset `0x46b00`), and all enabled stock Normal
regions are non-cacheable; stock uses R0–R11, the hook uses R12 and **R13 is
free**. Stock AP code does not write `CCR.DC` or perform cache maintenance.
The separate **L1C** core enables its own D-cache and has a cacheable
write-through region covering the quiet window (matching N3 `0900`), which is
a coherence caveat rather than an AP-cache blocker.

**Code discrepancy fixed:** this tree's `sdr/m7_cache.h` lacked the documented
CCSIDR `+1` fix (the earlier commit `119adba` was not an ancestor of the
branch) and `test_m7_cache.c` had T1–T10 only; the `+1` fix and T11 last-set/
last-way test were restored on 2026-12-25 and the host model passes.

**Still not enabled on N3 `1000`/`1300`:** `TARGET_N3_1000` still maps to the
G3-1400 refusal. Remaining work is a dedicated target ID/window policy,
live read-only MPU/CCR preflight (no `1000`/`1300` DTCM dump exists), quiet
window re-probe after fresh bring-up, and an approved volatile A/B with
corruption/restore checks (see `findings/sdr/m7-dcache.md` and archived
`n3-dcache.md`).

## 6. TX path / `pwr.bin` POC 2.3

**Proven:** default hooks keep TXDFE (`0x52080000..0x5209ffff`) writable and
refuse only CP/TX release `0x50013150..0x5001315f`; there is no `_tx.bin`/
`ODJI_TX_ENABLE` variant. N3 `1000`/`1300` plaintext maps TXDFE/L1C2; live
`1300` active block 0 read/write/restore and CP `0x802f` selection path are
verified. The host-only POC 2.1 gate is fail-closed and now includes
`n3-1300` alongside `n3-0900`/`n3-1000`/`g3-1400`/`g3-1600` (shared N3
`1000` hook).

**Unverified:** full TXDFE register/descriptor/DMA/power semantics, AP↔CP/L1C
sequencing, PA/FEM GPIO effect/sequence (GPIO 99 intended lever; never GPIO 96
without approval), whether active-block edits change radiated output (CP
`/2` scaling, L1C post-processing, per-unit `cali`, caches), and POC 2.4
cross-bench. Remaining host-only work: finish TXDFE/DMA/caliper static map,
add a POC 2.3 gate for table 0 only (`0x73000000..0x73001fff`, exact 32-request
plan, baseline/restore proof, reject blocks 1–14), strengthen backup hash
verification, and fix/verify `CMD_BENCH_TX` source/length bounds (current
handler lacks clamping; out-of-range source reset the hook live). Any live TX
needs dummy load, positive attenuator, reference receiver, verified backup and
explicit approval; no live TX is authorized by the offline gate.

## 7. Persistence, SD-card OS and `/vendor` mods

| Priority | Track | Missing live validation / blockers |
|---:|---|---|
| 1 | Pre-armed boot-time `sys_perf` perma-root on `1000`/`1300`, OTA survival, kill switch | Only `0900` has live cold-boot proof; `1000`/`1300` roots used host-planted hooks. Test cold boot with 16 hooks armed, new `perma.log` boot_id, `/data/dji/perma_off` kill switch, and a normal update-engine/OTA path. |
| 2 | DCS/`boot-adb.sh` persistence vs cleanup | `/data/dji` still holds DCS/test residue (`b.sh`, `odji_adb_lock`, `rearm_hooks.sh`, helpers, `cfg/`); audit/clean approved files while keeping `boot-adb.sh`/`usb_adb.sh` and verify DCS re-entry on demand. |
| 3 | N3 `/vendor` flat-mod bringup (`mod_sounds` first, then `menu-inject`, `display-hook`, `sdr-view`) | Live `/vendor` flow not validated under current framework; `1300` blockers: `su` denied `/data/local/tmp`, mods hardcode `/data/local/tmp/odji`, `vendor_push.py` only uses closed `19/31`. `mod_sounds` host-tested; use marker/`DISABLED` recovery and `/vendor ro` after. |
| 4 | SD-card OS repeatable cold-boot/carrier/kill/cancel/card-absent/rollback | One-shot `kexec -e` only; old autoboot carrier removed; card payloads drift (`499e8c61…` vs staged `c84c71cb…`); need 3–5 cold boots, failure gates, eMMC write-delta and stock-return verification. |
| 5 | BackgroundRecord/DVR + flat `capture`/`overlay-panel` | `NormalRecord`/H.264 encode live; `BackgroundRecord` landing/`RecordStreamSink`/codec ABI and N3 flat mod live checks pending (eMMC wear approval). |
| 6 | Residual | N3 `1100` live; dormant `md_upgrade.zip`/self-host helper; spare microSD/panic carrier; real-button passive input and 1300 interconnect surface. |

## 8. Cross-device and remaining subsystem tracks

| Track | Missing evidence | Priority / dependency |
|---|---|---|
| **X1 Cross-device** | G2 `01.10`/`01.12` runtime/SELinux/media vs other 13 builds; O4 Pro (`za530_pro`/`za5305`) unverified; SDR 2 TX/UVC persistence; O4 bench phases 0–7; G3 `1500` unavailable, G3 Pigeon relay and `duss-probe` O4-link capture; O3 compatibility; RC-N3/Motion 3/other controllers | P2/P3; hardware/external source |
| **X2 CEVA-X DSP** | ~333,554 unrecognized `.cells` across 7 N3 variants; no live DSP execution/loader path; Pigeon `X164/X450/X451` not indexed/live | P2 static/P3 live; external loader/licence |
| **X3 Battery/thermal** | Pack telemetry source unmapped; voltage rails unverified; no cross-state sampling or missing-data contract | P1/P2; read-only bench |
| **X4 Media/DVR/codec ABI** | Raw codec ioctl logger, zero-copy ION/dmabuf, BackgroundRecord live landing, integrated analog DVR soak/playback | P1/P2; approval (eMMC wear) |
| **X5 USB-C OTG host/I/O** | UVC `/dev/video*` capture, VBUS voltage/current, automatic role trigger, RNDIS throughput/DHCP, missing chip drivers, Wi-Fi monitor mode | P1/P2; meter/UVC source/dongle |
| **X6 Display/link latency** | Glass-to-glass stock vs `pc-display` vs `sdr-view`; moving-video panel acceptance; PWM channel ownership | P1/P2; optical source/approval |

## Documentation follow-ups

The audit also found stale statements in older pages (for example
`display-path.md` USB driver status, `otg-host-and-field-control.md` host-role
header, `usb-host-driver-options.md` runtime/G3 module-load text,
`permissive-mod-surface.md` N3 panel/DVR text, `dsp/n3-live-verification.md`
`.cells` status, `poc-backlog.md` G2/DVR states, `zv900-goggles2-recon.md`
reboot-to-root wording, `firmware/README.md`/`LEXICON.md` DVR status and the
roadmap test-count wording). Correct them when their owning track next runs,
with the dated source for each change; `check_docs.py` and the flow-snapshot
check remain the gate.

Raw research drafts are archived outside the repository at
`/home/lenny/.opendji-safe/n3-tracks-20261225/` (`bootloader-tee.md`,
`n3-1100.md`, `n3-0900-gaps.md`, `n3-analog-video.md`, `n3-dcache.md`,
`n3-tx-poc23.md`, `n3-persistence-os.md`, `cross-device-gaps.md`).
