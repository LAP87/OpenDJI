# Community persistent-root and recovery methods for Goggles 3 (ZV902) compared with our findings

**Status:** STATIC source read (v2, 2026-12-16; English re-issue of the 2026-12-16
Swedish original, two items updated where our own `upgrade_test` finding since closed
an open question). **Method:** static reading of three community repositories (cloned
and pulled under `references/repos/`, HEADs listed below) against our own findings
under `findings/root-and-security/`. **No connected hardware was touched** — no DUML
transmits, no adb commands, no writes to any device.

Evidence labels per `findings/README.md`: everything in this document is STATIC
(source read) unless marked otherwise. External repositories' own live claims are
EXTERNAL.

**Sources (updated with `git pull`):**

| Repo | HEAD | Target | Firmware |
|---|---|---|---|
| `references/repos/morrob955/OpenGoggles` (MIT) | `938a80d` | G3 `e3t_zv902` | v01.00.1600 (build 38460); installer accepts incremental `{38460, 32055}` (`installer.py:52`) |
| `references/repos/LeZed97/OpenG3` (AGPL-3.0) | `d2660cd` | G3 `e3t_zv902` | v01.00.1600 only (SHA-pinned `gps.default.so`, `install.rs:302`) |
| `references/repos/instant-picture/GogglesRoot-OpenDJI` (MIT) | `e8fb393` | G3 `e3t_zv902` | v01.00.1400 (build 32055) — **rebuilds our own OpenDJI artifacts** |

---

## 0. Summary

- OpenGoggles' persistent root is **two independent layers**, both verified in code:
  (A) an **`upgrade_test` saved-command trigger in `/cache`** that re-arms itself at
  every boot, and (B) an **18-byte `DT_NEEDED` patch of `/vendor/lib64/gps.default.so`**
  that loads their `/vendor/odji/b.so` into the `dji_services` domain at every boot.
  Neither survives an OTA or factory reset — by design ("an OTA update cannot brick the
  installation — it removes it", GogglesRoot-README:91).
- OpenG3 does persistent root with a **third variant of the same carrier**: a
  freestanding aarch64 `DT_INIT` constructor injected into the user's own
  `gps.default.so`, with SHA-256 pinning, a read-only destination allowlist, and a
  multi-layer boot watchdog.
- GogglesRoot-OpenDJI is a **repackaging of our artifacts** (built from `lap87/OpenDJI`
  2026-12-10 via `sdr/build.sh` + `mods/Makefile`) with the OpenGoggles root GUI — see
  §6 for the API surface we must not break.
- **Largest adoptable win for N3:** their `upgrade_test` saved-command mechanism matches
  the trigger we mapped on N3 — [`n3-upgrade-test-trigger.md`](n3-upgrade-test-trigger.md)
  documents the full stock boot chain (`start_dji_system` → `product_config.sh:239` →
  `start_upgrade_test.sh -r` → `upgrade_test load_cmd`) executing
  `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` via `system()` as uid 0 at ~9 s
  uptime. Their `gps.default.so` carrier does **not** port to N3 (verified in
  `n3-root-and-persistence.md:40-56`: N3 never loads `gps.default.so`).

---

## 1. Verification of the assigned claims

| Claim | Verdict | Evidence |
|---|---|---|
| "OpenGoggles uses upgrade_test saved-command" | correct | `app/goggles_gui.py:42` (`ARMED_CMD = "/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test"`), arming in `root_worker` (`goggles_gui.py:493-503`), payload `app/persist.sh` |
| "…+ gps.default.so patch" | correct (v1 installer, analog stack) | `analog_bundle/analg3n-src/installer/installer.py:69-71` (`OLD_NEEDED = b"libandroid_net.so\x00"` → `NEW_NEEDED = b"/vendor/odji/b.so\x00"`, `assert len == 18`), patch installed in `run_install` (`installer.py:1084`), carve `prepare_gps_hook` (`installer.py:876`) |
| "GogglesRoot-OpenDJI drives our artifacts" | correct | README:6-8 ("analog stack is freshly compiled from the OpenDJI repository (as of 2026-12-10)"), README:110-115 (provenance: whole stack from `lap87/OpenDJI`), README:127-131 (rebuild from our repo), `app/analog_feature_odji.py:5-20` ("a port of OpenGoggles' analog_feature.py, retargeted … to a freshly built OpenDJI artifact set") |

Nuance: in OpenGoggles' current package the `upgrade_test` trigger is the **root layer**
(permissive flip + UI swap + bring-up at boot) and the `gps.default.so` patch is the
**analog stack's boot hook** (`b.so` → `odji_boot.sh`). Their v1 `installer.py` does not
reference `upgrade_test` at all — the two layers are installed by different GUI buttons
and both are cleared by the unroot sweep (`app/analog_feature.py:354-362` counts
`/cache/upgrade_test/*` as root-layer files).

---

## 2. Method table (theirs vs ours)

Legend: implemented/verified by that project · partial/unverified · absent/negated.

| Capability | OpenGoggles | OpenG3 | GogglesRoot-OpenDJI | OpenDJI (ours) |
|---|---|---|---|---|
| **Session root — DUML door** | `0x1B` / set `07` / id `64` (fallback scan `60..6f`), payload `01`, success = USB disconnect; `enable_adb.py` + `installer.py:337-384` | Same door, reimplemented in Rust: `duml.rs:8,75-77` (`WMS=0x1B, CMDSET_WMS=0x07, ADB_ENABLE_CMD_ID=0x64`) | Same (`app/enable_adb.py`, a copy of OpenGoggles') | Same door: `tools/root/adb_enable.py` (toolya lineage, scan `0x60..0x6F`); verified live in `g3-root-and-comparison.md:3` (answers at `0x60–0x64`, disconnect at `0x65`) |
| **Session root on N3** | not a target | not a target | not a target | `19/31` `dji_blackbox` RCE (fw 0900) + `0x54/0x30` md-upgrade (1000+); `tools/duml/exp_blackbox_rce.py` |
| **SELinux permissive** | guarded devmem `0x17B6648` → read `32`, only if `0x01000100` write byte `0x17B6649=0x00` (`persist.sh:8-9`); alternative: toolya (`installer.py:468-520`) | Same technique + **second address `0x017E6888`** and structure-signature guard (`0x01000100`/`0x01000000`, offset +1) — `provision.rs:88-138` | identical to OpenGoggles | guard pattern present in our findings but no shipped flip routine for G3 |
| **Persistent root A: `upgrade_test` saved-command** | `/cache/upgrade_test/{persist.sh,UP_INFO_BLK_UP_TEST_SAVED_CMD,upgrade_info}` + 8 s delayed self-rearm (`persist.sh:18-27`) | does not use `/cache` at all | identical mechanism (GUI-embedded `PERSIST_SH`, `goggles_gui.py:45+`) | **N3: same primitive found and fully mapped** (`n3-upgrade-test-trigger.md`: rc + param file + saved-command path + boot caller); G3: not yet exercised by us |
| **Persistent root B: `gps.default.so` carrier** | 18-byte `DT_NEEDED` swap (`libandroid_net.so` → `/vendor/odji/b.so`), backup + MD5 + `chcon u:object_r:vendor_file:s0`, dlopen preflight | `DT_INIT` constructor (aarch64 raw-syscall stub) + SHA-256 pinning of pristine AND patched file | not used (only the `/cache` trigger) | vector verified on G3 fw 1400, byte-exact 18-byte window — "not implemented here" (`g3-root-and-comparison.md:58-61`); no N3 equivalent (`n3-root-and-persistence.md:40-56`) |
| **Survives OTA** | no — `/cache` and `/vendor` are wiped by OTA/factory reset, deliberately (GogglesRoot-README:91; OpenGoggles-README "A factory reset or firmware update wipes the installed files") | no (DJI Assistant reflash restores `/vendor`; watchdog removes the patch after repeated failed boots) | no (same wording, README:91) | no (our approach the same: A/B OTA rewrites `vendor`/`vendor_2`, `lk-boot-and-slot-fallback.md` §3.3) |
| **Reversibility** | uninstall sweep + 4-level backup restore incl. bit-exact 18-byte inverse (`installer.py:1165-1262`) | restore-GPS-then-delete, SHA-verified (`install.rs:449-480`), kill switch `/data/.openg3_disabled` | unroot + disarm + verify (port of OpenGoggles) | partition level: `safe_restore.py` 9 gates; `/vendor` level: policy in `SECURITY.md:5` |
| **Unbrick / recovery pages** | `--recover` (stuck `acm,adb` composition → guided power cycle, `installer.py:1320-1387`), `--restore-backup` (4 sources), `--menu` (5 options) | boot watchdog (self-disable after `MAXFAIL=5` un-acked boots, grace-ack 45 s, crash supervisor 5/120 s) + "DJI Assistant reflash is ultimate recovery" (`SAFETY.md`) | same as OpenGoggles root GUI; no unbrick page beyond the README risk table | `rescue-matrix.md` (13 modes) + `tools/rescue/n3_rescue.py` + `safe_restore.py` (backup/verify/restore/rehearse/selftest) |
| **Firmware support** | G3 1600 (hook); installer also accepts 1400 incremental | G3 1600 only (SHA pinning rejects everything else) | G3 1400 only (our hook build) | G3 1400 live-verified; N3 0900/1000/1100 profiles; G2/`zv900` recon |

---

## 3. Mechanisms in detail (with file paths / lines)

### 3.1 Session root — the DUML door

All three (and we) use **the same door on G3**: DUML to target `0x1B` (WMS), cmd_set
`0x07`, cmd_id `0x64`, payload `01`, host `0x2A`, over USB `2ca3:0020` interface 4
(`ff/43/01`, EP OUT `0x04` / IN `0x85`), after an init handshake that waits for `</dji>`.

- OpenGoggles: `app/enable_adb.py:24-30` (constants), `:66-79` (handshake, 4 frames +
  24 poll frames), `:79-86` (cmd `07/64` payload `01`); scan variants `0x60..0x6f` in
  `installer.py:358-384`.
- OpenG3: `desktop/openg3-core/src/duml.rs:8` documents the same triple; `enable_adb`
  in `duml.rs:297+`.
- Ours: `tools/root/adb_enable.py:5-12` — "grom-labs/toolya enables ADB (root) on
  Goggles 3 … cmd_id 0x64 … scans 0x60-0x6F", dry-run default, `--send --yes` required.

**Conclusion:** no difference in the door — the difference is wrapper quality
(OpenGoggles scan + disconnect detection; OpenG3 the same in Rust with a test vector
`duml.rs:362`; ours has dry-run default and requires `--yes`). On **N3** the door is a
different one (our `19/31` RCE, closed by the whitelist on fw 1000+, superseded by
`0x54/0x30`); the community repositories have no N3 session root at all.

### 3.2 SELinux permissive

- OpenGoggles flip: `app/persist.sh:8-9` — read `devmem 0x17B6648 32`; **only** if the
  value is `0x01000100`, write byte `0x17B6649 = 0x00`. Session-scoped (RAM, reset on
  reboot). Same poke in `app/analog_feature.py:263-271`.
- OpenG3 generalizes: `provision.rs:87-89` — `SELINUX_STATE_ADDRS =
  &[0x017b_6648, 0x017e_6888]`, signature guard also accepts `0x0100_0000`, enforce
  byte at offset `+1`; credit toolya (`NOTICE`). The most robust variant we have seen
  (multiple kernel builds, read-back confirmed write, `getenforce` verification after,
  `provision.rs:118-138`).
- Cross-check against our findings: `rescue-matrix.md` iron rules and
  `n3-root-and-persistence.md:44-46` (su:s0 vs dji_services policy) — the addresses are
  kernel-build-specific, so an N3 port requires its own address verification.

### 3.3 Persistent root A — `upgrade_test` saved-command (OpenGoggles / GogglesRoot-OpenDJI)

Exact files written, where, and in what order (`goggles_gui.py` `root_worker`):

1. `/cache/upgrade_test/persist.sh` (pushed, `chmod 755` — `goggles_gui.py:478-485`).
2. `/cache/upgrade_test/upgrade_info` — tag file:
   `upgrade_tag:client_saved_cmd_size\nvalue:0x<len>` (`goggles_gui.py:493-496`).
3. `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` — block file with the armed
   command `"/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test"`
   (`goggles_gui.py:497-503`), then `sync`.

Boot flow: the stock `upgrade_test` binary reads tag + block, runs the command via
`system()`, and **deletes the block file afterwards** — so `persist.sh` re-arms itself
from an **orphaned background subshell with `sleep 8`** (`persist.sh:18-27`; rationale
in the comment on lines 17-18: "the loader rm's the block file AFTER system() returns").
Two details worth copying:

- **The sh prefix is required** (`persist.sh:4-5`): "SELinux blocks EXEC of cache_file,
  but read+interpret is allowed (sh lives on verity /system)". The trigger never
  executes a `cache_file` — it has `/system/bin/sh` (on verity-protected `/system`, a
  trusted interpreter) *read and interpret* the script. This answers "how does it
  survive verity": the payload lives on `/cache` (not verity), the interpreter on
  `/system` (verity = untouched and trusted), and the `/vendor` patch (3.4) lives on
  `/vendor`, which is **not** dm-verity protected — all three repos remount `/vendor`
  rw freely (`installer.py:702-773`, `provision.rs:31-40`, GogglesRoot-README:135).
- **Proof log** for boot verification: `persist.log` with `persist_ran_boot_<N>` /
  `rearmed_boot_<N>` + `persist_proof_ok` (`persist.sh:13-14`), which the GUI reads to
  confirm the trigger actually ran after reboot (`goggles_gui.py:558-577`).

SELinux contexts: `/cache/upgrade_test/*` → `cache_file:s0` (matches our findings,
`n3-root-and-persistence.md:60-62`: `/cache` is `cache_file:s0`); the script flips
SELinux permissive itself (§3.2) before doing anything else. Which domain *executes*
the armed command: no repository documents it explicitly; on N3 our own finding has
since pinned the caller chain (init-spawned, root, `start_dji_system` → `load_cmd`,
see `n3-upgrade-test-trigger.md` §1) — the exact SELinux domain still needs the first
arming's audit lines (open question there §5).

OTA/reboot survival: `/cache` survives reboot but is **wiped by OTA and factory reset**
(GogglesRoot-README:91). Consequence: the trigger is per-firmware-generation and
self-cleaning — an OTA removes the root layer but cannot be bricked by it.

### 3.4 Persistent root B — `gps.default.so` carrier (OpenGoggles: DT_NEEDED, OpenG3: DT_INIT)

The carrier vector matches our findings exactly (`g3-root-and-comparison.md:53-61`):
`dji_sys` (`u:r:dji_services:s0`) opens the GNSS library once per boot ~15 s in
(via `libduml_hal.so` with full path + `dlopen`, "Opening GNSS lib ...").

- **OpenGoggles (DT_NEEDED swap):** byte-exact 18-byte replacement in `.dynstr`:
  `libandroid_net.so\0` → `/vendor/odji/b.so\0` (`installer.py:69-71`). Files written:
  `/vendor/lib64/gps.default.so` (patched in place), `/vendor/odji/*` (payload: `b.so`,
  `odji_boot.sh`, daemon, mods, themes). Context forced with
  `chcon -R u:object_r:vendor_file:s0 /vendor/odji` (`installer.py:1051`); file
  verification by MD5 after write; **live `dlopen()` + HMI preflight before any file is
  touched** (`installer.py:20-22`, `test_dlopen_gps` payload). The write path is
  two-domain (`installer.py:746-773`): `su` owns the rw remount, `dji_services` (via
  the blackbox RCE, `tools/root/vendor_push.py` — **our own tool, vendored in their
  tree**) owns `vendor_file` writes; remount ro afterwards.
- **OpenG3 (DT_INIT constructor):** patches the user's *own* copy on the PC
  ("extract → check → patch → push", `docs/PROVISIONING.md`), refuses everything except
  the pinned pristine SHA or their own patched SHA (`install.rs:302-303, 363-368`),
  backs up to `/data/openg3/gps.default.original` (mode 600, `install.rs:304, 413`),
  writes with `cat > dest` which **preserves inode and SELinux label**, SHA-verifies on
  the destination and automatically restores the backup if verification fails
  (`install.rs:392-408`). The constructor (`goggles/gpshook/openg3_gps_ctor.S`) is
  freestanding aarch64 (raw syscalls, double fork, exec of
  `/vendor/openg3/openg3_boot.sh`, parent returns immediately).
- **The verity question answered:** the patch survives verity *because* `/vendor` is
  not verity protected — only `/system` is (`restart_on_corruption`; OpenG3
  `provision.rs:26-28`: "one modified byte there and a reboot bricks the goggles with
  no known recovery"). What it does **not** survive is an OTA (the A/B updater rewrites
  the whole `vendor` partition) or a factory reset — both repos document this
  deliberately.

### 3.5 Unbrick/recovery vs our `tools/safe-restore/safe_restore.py`

| Aspect | OpenGoggles | OpenG3 | Ours (`safe_restore.py` + `rescue-matrix.md`) |
|---|---|---|---|
| Level | file (`gps.default.so`, `/vendor/odji`) | file (`gps.default.so`, `/vendor/openg3`) | **partition** (all 24 GPT + boot0/boot1, not rpmb) |
| Backup | 4 levels: local `backups/<ts>/gps.default.so.stock` → on-device `/data/local/tmp/odji_backup/…`, `/vendor/odji/…`, `/data/local/tmp/odji_v71_bak/…` → "already stock" → **bit-exact 18-byte inverse** reconstructed from the live patched file (`installer.py:1170-1204`) | on-device `/data/openg3/gps.default.original` (600) + SHA verification; NOBACKUP → defers to DJI Assistant reflash (`install.rs:453-466`) | manifest.json + sha256, re-read confirmed, `--complete`/`--live` drift check |
| Preflight before write | live `dlopen()` + HMI check of the candidate file *before* replace; MD5 readback after; remount ro | patched SHA must match exactly, else nothing is written; auto-restore on failed verification | 9 gates (G1–G9: `--write`, sha, size, SKU, active slot, `--allow-bootloader`, `--allow-env`, rpmb block, rw-mount check) + mandatory readback |
| Stuck-USB mode | `run_recover`: kill switch `DISABLED`, stock UI restart, try `setprop sys.usb.config rndis,mass_storage,bulk,acm`, else guided physical power cycle (`installer.py:1320-1387`) | covered by watchdog + kill switch | rescue-matrix mode 3b (G3 stuck in `acm,adb` → power cycle, live-verified 2026-12-11) |
| Boot protection over time | UI fallback after 10 s + log (`persist.sh:37-42`) | cross-boot fail counter `MAXFAIL=5` + grace-ack 45 s + crash supervisor 5/120 s + kill switch (`openg3_boot.sh:44-58, 96-118`) | sys_perf perma-root with kill switch `/data/dji/perma_off`; flock crash-guard in our mod loader |

**Philosophy difference:** their recovery is *feature-level* (restore the file you
patched, prove it with dlopen/MD5); ours is *platform-level* (full partition backup
before an experiment, gated writes). They are complementary — their file-level
verifications are cheap and should live *inside* our `/vendor` patch policy; our
partition backup covers what theirs does not (boot0/boot1/env brick states).

### 3.6 Firmware support (summary)

- OpenGoggles: G3 **1600** for the analog hook (`analog_feature.py:33-35`, README
  Firmware section); installer incremental gate `{38460, 32055}` (`installer.py:52`);
  the `enable_adb.py` doc string names 1300 as the reconstructed reference.
- OpenG3: G3 **1600** only — refuses to touch the device if the `gps.default.so` SHA
  deviates (`install.rs:364-368`).
- GogglesRoot-OpenDJI: G3 **1400** only (our hook build); "the hooks are not
  interchangeable" (README:92).
- Ours: G3 1400 live-verified (`g3-root-and-comparison.md`), N3 profiles in
  `n3-root-and-persistence.md`, G2 recon `zv900-goggles2-recon.md`.

---

## 4. Safety and reversibility differences

1. **Write surface and blast radius.** OpenGoggles' root layer (A) writes **only
   `/cache` + `/data/local/tmp`** — no stock file is overwritten; reversibility =
   delete the files (GogglesRoot "Safety and brick-risk summary", README:126-136; "The
   goggles' AP bootloader partitions and `env` are never written"). The
   `gps.default.so` layer (B) and OpenG3 patch a **stock file in `/vendor`** —
   reversible only via backup/inverse/reflash. OpenG3 has the strictest discipline
   (destination allowlist with an exact-one-path exception `provision.rs:31-40`,
   SHA pinning of both before and after).
2. **Fail-safe coverage.** OpenG3 is alone in having a **cross-boot guard**: a counter
   that disables persistence after 5 un-acked boots (`openg3_boot.sh:54-60`) — a broken
   mod cannot create a boot loop at all. OpenGoggles has within-boot fallback (UI
   fallback 10 s, black-screen watchdog in the stack) but **no self-disable across
   boots**; their risk is a bad `persist.sh` running at every boot until a human
   intervenes. Our equivalent (flock crash-guard, 5 dirty starts/120 s → auto-disable)
   is within-session, not across boots.
3. **Verification depth.** OpenGoggles: dlopen preflight + MD5 + chcon + two-domain
   writes. OpenG3: SHA pinning + verified push (temp+mv+sha) + in-place write with
   label preservation + auto-restore. Ours: MD5 + remount-ro policy (`SECURITY.md:5`),
   9-gate partition tooling. The combination of OpenG3's *push_verified* + OpenGoggles'
   *dlopen preflight* is the best state and partially missing in our file-level flow.
4. **The G3 restart problem.** Our rescue-matrix records that `reboot` is **denied from
   the adb context on G3** (LSM wall; physical power cycle required,
   `rescue-matrix.md:75-77`). OpenG3 solves it:
   `runcon u:r:dji_services:s0 setprop sys.powerctl reboot` after the permissive flip
   (`install.rs:483-492`). A direct improvement to our G3 procedures.
5. **Attitude to OTA.** All three accept that root does **not** survive OTA and use
   that as a safety property ("an OTA update cannot brick the install — it removes
   it"). Our findings (`lk-boot-and-slot-fallback.md` §3.3, `update-engine-repair.md`
   §6) give the involvable reason: OTA rewrites whole `vendor`/`vendor_2` partitions
   and scrubs the last 512 B of both boot partitions — a `/vendor` patch **cannot**
   survive OTA without breaking the OTA signature chain, so "self-removing on OTA" is
   the correct goal, not a deficiency.
6. **License and policy.** OpenG3 (AGPL-3.0) ships **no DJI blobs** — extract in place
   with SHA pinning; OpenGoggles ships open payload binaries but no DJI blobs;
   GogglesRoot repacks our MIT artifacts. If we adopt their patterns we must keep
   AGPL code (OpenG3) separate from MIT/original work (OpenGoggles' persistence is per
   their THIRD-PARTY.md:11-15 "independent original work, developed before this
   project was aware of OpenDJI").

---

## 5. Portability to N3 — does their G3 method work on N3 firmware?

Per component (the E3T family `zv300`/`zv902` shares the SoC, not all boot properties):

| Component | Ports to N3? | Rationale |
|---|---|---|
| Session root via DUML `07/64` | no | N3 has no WMS-ADB door in our dumps; our doors are `19/31` (fw 0900) / `0x54/0x30` (1000+), `n3-root-and-persistence.md:1-2`, `rescue-matrix.md:51` |
| devmem SELinux flip | probably, address unverified | Same E3T kernel family, but the `selinux_state` address is kernel-build-specific (OpenG3 needs two addresses on G3 alone). Must be pinned per N3 build before use |
| `upgrade_test` saved-command | **yes — the leading candidate** | Our N3 finding maps the same primitive end to end (`n3-upgrade-test-trigger.md`): stock boot chain runs `upgrade_test load_cmd` as uid 0 at ~9 s, saved commands in `/cache/upgrade_test/`. To verify on device: (1) tag parsing (`client_saved_cmd_size`) in N3's binary (decomp already confirms `load_saved_cmd() @ 0x10d1a0`), (2) the executing domain, (3) that the domain may read `cache_file` + exec `/system/bin/sh` + write `persist.log`, (4) devmem flip from that domain |
| `gps.default.so` DT_NEEDED/DT_INIT | **dead on N3** | Verified: N3's `gps.default.so` (130,936 B) is never loaded — no `gps.default` literal in any loading library, zero `dlopen` in `dji_sys`, GNSS goes via the `/dev/gps_dev` duss_hal node; "orphaned vendor blob" (`n3-root-and-persistence.md:40-50`). Future carrier windows noted there: only `libduml_util.so\0` (16 B) → `libodji_boot.so\0` (16 B) if a boot-loaded vendor lib ever appears |
| Boot-watchdog pattern (UI swap, kill switch, fail counter) | yes | N3's `dji_glasses` has 100 % matching key mappings/devices with G3 (`g3-root-and-comparison.md:19`), and our mod loader is already shared; `dji_services` can map `vendor_file` but not `/data` even on N3 (`selinux-and-injection.md`) — the same conditions OpenG3's `/vendor/openg3` placement builds on |

**Answer:** their G3 method does **not** transfer as a whole to N3 — and none of it is
needed as a whole. The session-root door and the `gps.default.so` carrier have no N3
equivalents (the former we already solve with `19/31`/`0x54/0x30`; the latter is proven
dead). What **plausibly ports** — and what our findings now actively support — is the
`upgrade_test` saved-command trigger as perma-root complement to the `sys_perf`
filename hooks: it is independent of the rotation behavior, writes no stock files, and
we have mapped the identical rc + saved-command surface on N3. The port is a bounded
verification task (the four points above), not a new RE track.

---

## 6. The OpenDJI artifact surface GogglesRoot-OpenDJI builds on (do not break)

GogglesRoot-OpenDJI consumes the following from our repository (`README:110-131`,
`app/analog_feature_odji.py:5-20`) — all built 2026-12-10 from `lap87/OpenDJI`:

- **Build entries:** `sdr/build.sh` (requires `arm-none-eabi-gcc` + clang) and
  `mods/Makefile` with targets `CC=aarch64-linux-android28-clang all`
  (NDK r31-beta1 linux-arm64).
- **Artifact filenames (the contract):** `s2_ap_hook_g3.bin`, `s2_sdr_daemon`,
  `s2_usb3_ctl`, `die_probe`, `libodji_loader.so`, `mod_display_hook.so`,
  `mod_input_guard.so`, `mod_menu_inject.so`, `mod_analog_menu.so`, `mod_sdr_view.so`,
  `mod_sounds.so`, `mod_background.so` + `analog-menu/themes` (six palettes).
- **On-device layout contract:** `ODJI_MODS_DIR=/data/local/tmp/odji/mods` ("layout
  identical"), `analog.conf` (`mode=`), the `analog-on` marker, `sdr-canvas.bin`,
  `bringup_on.sh` with `HOOK=/data/local/tmp/s2_ap_hook_g3.bin` (retarget vs
  OpenGoggles' `s2_ap_hook.bin`), on-demand trigger: the first `set-mode analog`
  command from the menu.
- **Our tools they cite/recommend:** `tools/safe-restore/safe_restore.py backup`
  (recommended before first install, README:113), `tools/root/vendor_push.py --probe`
  (the `installer.py` upstream), `tools/root/adb_enable.py` ("DUML constants
  byte-identical", `installer.py:54`), the `tools/keep_awake.sh` pattern.
- **They are waiting on:** "Upstream OpenDJI has open PRs adding a native 1600 target"
  (README:92).

Consequence: do not rename the artifacts above or move `ODJI_MODS_DIR` without a
deprecation cycle; keep `sdr/build.sh` and the `mods/Makefile` targets stable as an API
(names + placement). Note that OpenGoggles' vendored tree (`analg3n-src/tools/`)
contains an **older snapshot** of our `tools/` (their `safe_restore.py` differs from
our HEAD) — their installer imports `tools/root/vendor_push.py` relative to the
vendored copy, so changes to our `rce_cmd` signature affect them only at their next
re-vendoring.

---

## 7. To adopt (prioritized)

### 1. `upgrade_test` saved-command trigger with delayed self-rearm — as N3 perma-root and G3 root layer

**What:** the `/cache/upgrade_test/` triptych (script + `UP_INFO_BLK_UP_TEST_SAVED_CMD` +
`upgrade_info` tag), the sh-prefix pattern (`/system/bin/sh` interprets, never executes a
`cache_file`), the orphaned 8 s re-arm (the loader removes the block file after
`system()` returns), and the proof log for boot verification.

**Why:** (i) we have now mapped the identical mechanism on N3
(`n3-upgrade-test-trigger.md`) — a validated perma-root path that does not depend on the
`sys_perf` rotation quirks (4-directory arming, rotation clear) or on the
`boot-adb.sh` file's existence; (ii) on G3 it gives a persistent-root design that
touches no stock file — safer than the gps patch as a first step and compatible with
our rescue matrix (matrix mode 2 "Root lost after reboot" resolves without a host);
(iii) trivial reversibility and OTA safety (self-removing). Sources: `persist.sh`,
`goggles_gui.py:493-503`, GogglesRoot-README:13.

**Caveats:** pin the N3 domain + tag format on device (§5) before making it the
default; keep the `perma_off` kill-switch convention; the stock loader already runs at
~9 s uptime on N3 (kmsg-evidenced), so no extra boot hook is needed there.

### 2. OpenG3's anti-brick watchdog + patch discipline — into our mod framework and a future G3 vendor patch

**What:** cross-boot fail counter with self-disable (`MAXFAIL=5` un-acked boots) +
grace-ack (`GRACE=45` s healthy boot resets the counter) + kill switch
(`/data/.openg3_disabled`) + crash supervisor (5/120 s → stock UI); SHA-256 pinning of
both pristine and patched file; `push_verified` (temp name + `mv` + sha check);
destination allowlist with an exact-path exception.

**Why:** our protection model today ends at session end (flock guard within session,
`rescue-matrix.md` mode 4) — a persistence rollout without a cross-boot guard can
create a boot loop that only an OTA/factory reset breaks. OpenG3's pattern is the most
developed we have seen; reimplement it in our loader (`mods/loader/`) without license
contamination (AGPL = reimplement, do not copy code). Their `/vendor/openg3` insight
(mods under `vendor_file` so `dji_services` can map them *while enforcing*;
`/data/local/tmp` cannot) confirms our `selinux-and-injection.md` model and should
decide where we place perma-root payloads on G3.
Sources: `openg3_boot.sh:22-58, 96-118`, `provision.rs:31-66`, `install.rs:289-447`.

### 3. OpenGoggles' file-level restore discipline for `/vendor` patches — into `tools/safe-restore/`

**What:** (a) live `dlopen()` + HMI preflight of the *candidate file* before it replaces
the stock file, (b) a 4-level backup search ending in **bit-exact 18-byte inverse
reconstruction** from the patched live file (last resort when no backup exists),
(c) MD5 readback + `chcon u:object_r:vendor_file:s0` + remount ro after write,
(d) the `run_recover` pattern for a stuck `acm,adb` composition (kill switch → stock UI
→ guided power cycle).

**Why:** when we implement the G3 gps patch (our `g3-root-and-comparison.md:61` requires
"backup-first + MD5-verify + revert") this provides concrete, field-proven builds for
each step; the inverse reconstruction is a unique final safety layer when a backup is
missing; `run_recover` matches our rescue-matrix mode 3b but is automated.
`safe_restore.py` keeps its partition role — this is the file-level complement.
Sources: `installer.py:876-953` (backup+patch), `:1165-1262` (4-level restore),
`:1320-1387` (recover).

### Bonus (noted, not top-3)

- **`runcon u:r:dji_services:s0 setprop sys.powerctl reboot`** (OpenG3
  `install.rs:483-492`): soft reboot on G3 despite the LSM wall from `su:s0` — would
  simplify every G3 procedure in the rescue matrix that currently ends with a physical
  power cycle.
- **The second `selinux_state` address `0x017E6888` + structure-signature guard**
  (OpenG3 `provision.rs:87-89`): makes our devmem flip robust against kernel drift.
- **On-demand modem hook** (GogglesRoot v1.0.21): hook Sparrow2 at the first ANALOG
  selection instead of at boot — lowers boot risk and boot time; consider as default in
  our N3/G3 stack.
- **`persist.sh` stale-frequency cleanup:** the GogglesRoot variant's per-boot cleanup
  (deleting `sdr-canvas.bin`, resetting `mode=`) prevents frozen HUD rows — a small
  free win.

---

## 8. Open questions (to verify on device, in a coordinated hardware session)

1. N3: pin the `upgrade_test` chain exactly — the executing domain (read from the first
   arming's audit lines), `cache_file` access from that domain, devmem flip from the
   same. (The caller chain and tag format are already pinned — see
   `n3-upgrade-test-trigger.md`; then update `n3-root-and-persistence.md` §5 and
   `rescue-matrix.md` mode 2.)
2. G3: confirm armed saved-commands execute with a domain that can read `cache_file` +
   write `/cache/upgrade_test/persist.log` (OpenGoggles prove it indirectly via the
   proof log but never name the domain).
3. G3 1600: our `gps.default.so` SHA for 1400 vs OpenG3's pinned 1600 SHA (`57a7043d…`)
   — build a firmware matrix if we create our own patch.
4. Compatibility OpenGoggles installer ↔ our vendored `vendor_push.py` snapshot in
   their tree (if we change the `rce_cmd` API, notify upstream).

---

## 9. Sources (primary, all under this repository)

- `references/repos/morrob955/OpenGoggles/` — `README.md` (34-62, 148-160),
  `app/persist.sh`, `app/enable_adb.py`, `app/goggles_gui.py` (42-110, 417-577),
  `app/analog_feature.py` (143-152, 344-436),
  `analog_bundle/analg3n-src/installer/installer.py` (1-80, 337-384, 445-520, 702-773,
  842-953, 969-1163, 1165-1428), `THIRD-PARTY.md` (11-15).
- `references/repos/LeZed97/OpenG3/` — `README.md`, `docs/PROVISIONING.md`,
  `docs/SAFETY.md`, `desktop/openg3-core/src/provision.rs`,
  `desktop/openg3-core/src/duml.rs`, `desktop/openg3-core/src/gpshook.rs`,
  `desktop/openg3/src/install.rs`, `goggles/gpshook/openg3_gps_ctor.S`,
  `goggles/scripts/openg3_boot.sh`.
- `references/repos/instant-picture/GogglesRoot-OpenDJI/` — `README.md` (6-13, 26,
  89-113, 115-131), `app/goggles_gui.py` (45-110, 548), `app/analog_feature_odji.py`
  (5-32, 178-185, 299-317, 411-417), `analog_bundle/bringup_on.sh`.
- Ours: `findings/root-and-security/g3-root-and-comparison.md`,
  `n3-root-and-persistence.md`, `rescue-matrix.md`, `lk-boot-and-slot-fallback.md`,
  `selinux-and-injection.md`, `n3-permaroot-hunt.md`, `n3-upgrade-test-trigger.md`;
  `tools/root/adb_enable.py`, `tools/root/vendor_push.py`,
  `tools/safe-restore/safe_restore.py`; `SECURITY.md`.
