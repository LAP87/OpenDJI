# Boot and recovery research

[All findings](../README.md) · [N3 recovery evidence](n3-recovery-evidence.md) · [Recovery tools](../../tools/safe-restore/README.md)

[Write risk and recovery limits](n3-write-risk-review.md) cover the N3 hazard register.

## Recovery and startup

Start with the [recovery matrix](rescue-matrix.md) to find the relevant failure mode.

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/rescue-matrix.md`](rescue-matrix.md) | Failure-mode → recovery matrix (13 modes; 13 = post-SDR parked state, live-verified), entry-surface table, standing pre-flight procedure, iron rule: never trust `ps` for the dji services (`hidepid=2` + SELinux); tools: `tools/rescue/n3_rescue.py`, `tools/safe-restore/safe_restore.py` (full 26-target kit + live write-path `rehearse`) | LIVE (N3 `fw 0900`, 2026-12-12/16) |
| [Boot chain overview](lk-boot-and-slot-fallback.md#boot-chain-overview) | GPT & `mmcblk0boot0/1`, `UNR0` dual-copy KV spec, `dji_update_engine` `unrd` + `MMC_IOC_CMD` slot flip, 9-gate `safe_restore` & BootROM rescue | ✅ / ⚠️ |
| [`root-and-security/lk-boot-and-slot-fallback.md`](lk-boot-and-slot-fallback.md) | AP LK A/B (boot0=fw1000/boot1=fw0900 LK, doubly encrypted), UNR0 env key census (30 keys live), `crash_counter` fallback machinery, EXT_CSD[179] mapping, `unrd`/`mmc_utils bootarea` repair, 4 rescue procedures | ⚠️ static |
| [`root-and-security/update-engine-repair.md`](update-engine-repair.md) | `dji_update_engine` = AOSP recovery (CLI + `/cache/recovery/command`, no DUML), 2-layer verify (TEE fw_verify skipped for unsigned; RPMB anti-rollback never), interrupted-OTA power-cut matrix, `boot_control -m/-c/-e`, safe rewrite procedures | ⚠️ static |

## Device comparisons

For Goggles 2, see the [ZV900 observations](zv900-goggles2-recon.md).

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/g3-root-and-comparison.md`](g3-root-and-comparison.md) | G3 (`ZV902`, `fw 1400`) session ADB root (`07/60..65`), USB composition switch, shared C5 die, G3-only Iris6/CPLD/input hardware | ✅ |
| [`root-and-security/n3-root-and-persistence.md`](n3-root-and-persistence.md) | N3 `fw 0900` `dji_blackbox` `19/31` RCE → `boot-adb.sh` (`u:r:su:s0`), `sys_perf` rotation behavior, host auto-root, `fw 1000` whitelist fix | ✅ |
| [`root-and-security/n3-permaroot-hunt.md`](n3-permaroot-hunt.md) | Perma-root sweep: `swarm_md_upgrade_task` (`dji_sys`, root, unzips+execs `/blackbox/system/md_upgrade.zip`), `agent_internal_script_upgrade` (`/data/upgrade/temp.zip`), hardcoded FTP creds, no init-service exec from writable paths | STATIC |
| [`root-and-security/n3-upgrade-test-trigger.md`](n3-upgrade-test-trigger.md) | **Perma-root vector closed:** stock boot chain (`start_dji_system` → `product_config.sh:239` → `start_upgrade_test.sh -r` → `upgrade_test load_cmd`) executes `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` via `system()` as uid 0 at ~9 s uptime; three-file arming on `/cache`, sh-prefix trick, one-shot self-rearm; also a no-host rescue vector; arming pending a bench session | LIVE chain + STATIC decomp |
| [`root-and-security/fw1300-sweep.md`](fw1300-sweep.md) | N3 `01.00.1300` fetched + verified from the Assistant-2 cache (DDD 404s); `UFIE`-encrypted with an unpublished key → no offline extraction; 0900↔1000 re-verification table (`19/31` whitelist gate, `0x54/0x30` identical, `upgrade_test` chain bit-identical); 1300 root-surface survival plausible, unproven | STATIC (fetch verified) |
| [`root-and-security/community-methods-comparison.md`](community-methods-comparison.md) | Community persistent-root/unbrick methods (OpenGoggles, OpenG3, GogglesRoot-OpenDJI) vs ours: method table, SELinux flips, `gps.default.so` carrier, `upgrade_test` trigger, anti-brick watchdog discipline, the OpenDJI artifact surface GogglesRoot depends on | STATIC source read |
| [`root-and-security/n3-duss-event-self-helper.md`](n3-duss-event-self-helper.md) | In-process `duss_event_send_self` helper for the self-host `0x54/0x30` event: 4-byte `bl` patch at `libduml_frwk.so` `0x1a850c` (`0x97ffaf75` → `0x97ffb769`), freestanding aarch64 `odji_patch_bl`, word-checked patch/restore via `dji_services`; not live-tested | ⚠️ offline build |

## System services and formats

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/selinux-and-injection.md`](selinux-and-injection.md) | `su:s0` vs `dji_services` vs `init` boundaries, two-domain `/vendor` push, `unrd_flush` / `allowx` gating, `dcs_server` live behavior, reflective ELF64 loader | ✅ / ⚠️ |
| [`root-and-security/devmem-and-writes.md`](devmem-and-writes.md) | `/dev/mem` and write primitives across N3/G3/O4/G2: signature-guarded G3 `selinux_state` flip, N3 EPERM/no permissive toggle, O4 `0x011c5998`, Pigeon `/dev/mem`, two-domain `/vendor`/`/cache`/block write matrix, `upgrade_test` trigger and 2026-12-18 live `ctl.loadrc`/flat N3 updates | ✅ / ⚠️ |
| [`root-and-security/crypto-and-containers.md`](crypto-and-containers.md) | `IM*H` v2, `UFIE` encryption in `1100+`, `TBIE/TKIE` Sparrow2 containers, `flight_record` v14 XOR decode, `dji_ftpd` & keychain | ⚠️ |
| [`root-and-security/ap-entry-surfaces.md`](ap-entry-surfaces.md) | 30+ host-reachable surfaces (adbd dual-dead on stock N3, TCP 5555 whenever adbd runs, `wifi_factory` branch dead code, mass-storage LUN = raw userdata RW, wms factory event `setenforce 0` trap), failure-class playbook | ⚠️ static |

## Research plans

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/n3-next-rw-goals.md`](n3-next-rw-goals.md) | Next RW goals (plan): OTA survival (`sys_perf` byte-identical 0900/1000, `/data`+`/blackbox` survive, `19/31` closes) and `/vendor`/UI mods (no N3 vendor persistence; `mod_sounds` first test, `display-hook` hazard) | ⚠️ plan |
| [`root-and-security/o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md) | Air-side plan for O4 Air Unit / Pro (`za530`/`za5305`): same `dji_blackbox` `19/31` RCE at dst `0x1D`, identical USB DUML pipe (`2ca3:0020` MI4 `0x04/0x85`), goggles-route fallback (`ve_air 0x82/0x86`, `s_to_p_air 0xf2`), `UFIE`/PRAK limits, first-session steps and payload list | HYPOTHESIS |

[N3 removable storage observations](n3-recovery-evidence.md) cover the recovery media.
