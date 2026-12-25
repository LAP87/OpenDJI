# Boot and recovery research

[All findings](../README.md) · [N3 recovery evidence](n3-recovery-evidence.md) · [Recovery tools](../../tools/safe-restore/README.md)

## Recovery and startup

Start with the [recovery matrix](rescue-matrix.md) to find the relevant failure mode.

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/rescue-matrix.md`](rescue-matrix.md) | Failure-mode → recovery matrix (12 modes), entry-surface table, standing pre-flight procedure; tools: `tools/rescue/n3_rescue.py`, `tools/safe-restore/safe_restore.py` (full 26-target kit + live write-path `rehearse`) | ✅ live (N3 `fw 0900`, 2026-12-12) |
| [Boot chain overview](lk-boot-and-slot-fallback.md#boot-chain-overview) | GPT & `mmcblk0boot0/1`, `UNR0` dual-copy KV spec, `dji_update_engine` `unrd` + `MMC_IOC_CMD` slot flip, 9-gate `safe_restore` & BootROM rescue | ✅ / ⚠️ |
| [`root-and-security/lk-boot-and-slot-fallback.md`](lk-boot-and-slot-fallback.md) | AP LK A/B (boot0=fw1000/boot1=fw0900 LK, doubly encrypted), UNR0 env key census (30 keys live), `crash_counter` fallback machinery, EXT_CSD[179] mapping, `unrd`/`mmc_utils bootarea` repair, 4 rescue procedures | ⚠️ static |
| [`root-and-security/update-engine-repair.md`](update-engine-repair.md) | `dji_update_engine` = AOSP recovery (CLI + `/cache/recovery/command`, no DUML), 2-layer verify (TEE fw_verify skipped for unsigned; RPMB anti-rollback never), interrupted-OTA power-cut matrix, `boot_control -m/-c/-e`, safe rewrite procedures | ⚠️ static |

## Device comparisons

For Goggles 2, see the [ZV900 observations](zv900-goggles2-recon.md).

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/g3-root-and-comparison.md`](g3-root-and-comparison.md) | G3 (`ZV902`, `fw 1400`) session ADB root (`07/60..65`), USB composition switch, shared C5 die, G3-only Iris6/CPLD/input hardware | ✅ |
| [`root-and-security/n3-root-and-persistence.md`](n3-root-and-persistence.md) | N3 `fw 0900` `dji_blackbox` `19/31` RCE → `boot-adb.sh` (`u:r:su:s0`), `sys_perf` rotation behavior, host auto-root, `fw 1000` whitelist fix | ✅ |
| [`root-and-security/n3-permaroot-hunt.md`](n3-permaroot-hunt.md) | Perma-root sweep: `swarm_md_upgrade_task` (`dji_sys`, root, unzips+execs `/blackbox/system/md_upgrade.zip`), `agent_internal_script_upgrade` (`/data/upgrade/temp.zip`), hardcoded FTP creds, no init-service exec from writable paths; **LIVE N3 `1000` §9**: DCS `0x8e` `msg_send` file-server upload + subcmd2/8 `import_exist` tar traversal root entry; **LIVE N3 `1300` §9** repeated the same DCS root chain on stock `1300`/38448 Enforcing (2026-12-24); **STATIC §10**: op1/open uses arm64 `O_RDWR|O_CREAT|O_DIRECT` (creates `/blackbox/upgrade/<basename>` at open), ACK-attr suppression explains silent op1 responses, op1 is a basename-restricted write primitive without direct exec | ✅ static + **LIVE** N3 `1000`/`1300` DCS root path |
| [`root-and-security/n3-duss-event-self-helper.md`](n3-duss-event-self-helper.md) | In-process `duss_event_send_self` helper for the self-host `0x54/0x30` event: 4-byte `bl` patch at `libduml_frwk.so` `0x1a850c` (`0x97ffaf75` → `0x97ffb769`), freestanding aarch64 `odji_patch_bl`, word-checked patch/restore via `dji_services`; not live-tested | ⚠️ offline build |

## System services and formats

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/selinux-and-injection.md`](selinux-and-injection.md) | `su:s0` vs `dji_services` vs `init` boundaries, two-domain `/vendor` push, `unrd_flush` / `allowx` gating, `dcs_server` live behavior, reflective ELF64 loader | ✅ / ⚠️ |
| [Runtime SELinux permissive](selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module) | Switch N3/G3 SELinux between enforcing and permissive at runtime with a kernel module loaded from a labelled ext4 image; `tools/root/n3_selinux.py` | ✅ live (N3 `0900` RCE, N3 `1000`/`1300` and G3 `1400`/`1600` `sys_perf`; N3 `1100` offline-prepared) |
| [`root-and-security/runtime-permissive-surface.md`](runtime-permissive-surface.md) | Scope of runtime permissive (capability/DAC/userspace/other LSM limits), module ABI/`kheaders.ko`/vermagic/embedded configs/export table, N3 `1000`/`1300`/`1100`/G3 applicability, storage alternatives, PR #92 review follow-ups and validation plan; Phase 2.2 stock N3 Enforcing module-load/dmslice evidence; N3 `1000`/`1300` live validation and 2026-12-24 G3 `1600`/`1400` runtime toggle/LSM-wall comparisons | ✅ static/offline + **LIVE** N3 Enforcing/SD-OS and G3 `1600`/`1400` runtime toggle/LSM |
| [`root-and-security/phase6-offline-targets.md`](phase6-offline-targets.md) | Phase 6 target profiles/build/transport for N3 `0900`/`1000`/`1100`/`1300` and G3 `1400`/`1600`: `kheaders.ko`/vermagic/config/CIL/sys_perf hashes, exact-vermagic module builds, sys_perf hook transport and module-vermagic checks; live G3 `1600` SD-OS (Permissive) audit/pivot (§6), stock **Enforcing** carrier audit/probe load (§7), stock N3 `1000` sys_perf/dmslice/module/restore validation + rollback (§8), stock G3 `1600` runtime-permissive toggle + Enforcing/Permissive LSM-wall comparison with live CLI `status` (§9), stock G3 `1400` slot-2 live audit/runtime-permissive/LSM/slot-1 return (§10), stock N3 `1300` A/B flash/DCS root/runtime-permissive live validation (§11), N3 `1100` offline preparation (§12), and N3 `1300` SDR parity/daemon A/B/pool-gate cadence/privileged metrics under Enforcing (§13); N3 `1000`/`1300` and G3 `1400`/`1600` live-enabled, N3 `1100` pending live validation; target identity uses immutable device+build (runtime `dji.prop.external_version` stale/absent only warns) | ✅ static/offline + host-verified + **LIVE** N3 `1000`/`1300` and G3 `1600`/`1400` SD-OS/Enforcing/runtime-permissive; G3 `1500` no public artifact (metadata only) |
| [`root-and-security/n3-selinux-hardening.md`](n3-selinux-hardening.md) | Phase 2.1 hardening of `n3_selinux` (inline cred cleanup/`__put_cred`, checked writes/close, fail-closed dmslice mountinfo/`st_rdev`/alignment/range checks, strict Python slot/install checks, remote stderr, remount warning, disable SHA, restore without dmslice) plus Phase 2.2 live validation on stock N3 `0900` Enforcing (full `status`/`enable`/`disable`/`restore`, dmslice mountinfo/`BLKGETSIZE64`/mounted refusal, ext4 `module_load`, resident GPL v2 no-op, negative tmpfs/`/data/local/odji` loads, absent-dmslice restore fix); TCP 4444 residual documented/closed after each run | ✅ live (N3 `0900` Enforcing; G3 `1600`/`1400` toggle/LSM 2026-12-24) + ⚠️ host/static; spare SD/panic pending; G3 `1500` no public artifact (metadata only) |
| [`root-and-security/n3-runtime-permissive-live-audit.md`](n3-runtime-permissive-live-audit.md) | Phase 3 stock N3 `0900` runtime-permissive audit: full capabilities/namespaces for `su`/`dji_services`/`dji_glasses`/`dji_sys`/`dji_media_server`, Enforcing vs Permissive proc/dmesg/iomem/kallsyms/modules/pstore/debugfs/sysctl access, built-in USB/PWM/uinput drivers, `kexec -c -l/-u`, backed-up `panic` write/restore, read-only `ptrace` of `dji_glasses`, real `LD_PRELOAD` `resource-redirect` (`RTLD_NEXT`) from `/data/local/tmp/odji` and tmpfs; `mount --bind` `EINVAL` under Permissive; BackgroundRecord live start/landing pending | ✅ live (N3 `0900`); some items pending |
| [`root-and-security/kernel-export-matrix.md`](kernel-export-matrix.md) | Kernel export matrix: N3 `0900` (5,410 non-GPL / 4,707 GPL-only), G3 `1600` production (+8 non-GPL incl. `dji_iris_*`/LZ4), G3 `1400`/`1600` `Image_k2` identical PREL32 tables; key symbol/export verification and format finding | ⚠️ static/offline |
| [`root-and-security/kernel-module-build-chain.md`](kernel-module-build-chain.md) | Out-of-tree GPL v2 module build chain from `kheaders.ko` real headers: `struct module` `0x380` (name `0x18`, init `0x188`, exit `0x330`), arm64 placeholder sections and vermagic across N3 `0900`/`1000` and G3 `1400`/`1600`; live GPL v2 no-op load/unload validated on N3 `0900` Enforcing, G3 `1600` probe/one-shot loads 2026-12-23/24, and G3 `1400` one-shot module load 2026-12-24 | ✅ live N3/G3 `1600`/`1400` loads + ⚠️ host/static |
| [`root-and-security/dji-kernel-subsystems.md`](dji-kernel-subsystems.md) | DJI kernel config matrix, 18 `dji_display_*` API signatures, `/dev/mem` `DEVMEM_ADDR_LIMIT`/`DJI_STRICT_MEM` gates, SELinux disable/writable-hook conditions and monitor subsystem map | ⚠️ static/offline |
| [`root-and-security/crypto-and-containers.md`](crypto-and-containers.md) | `IM*H` v2, `UFIE` encryption in `1100+`, `TBIE/TKIE` Sparrow2 containers, `flight_record` v14 XOR decode, `dji_ftpd` & keychain | ✅ ZV300 `1100`/`1300` & ZV900 on-device / ⚠️ offline |
| [`root-and-security/on-device-fw-verify-oracle.md`](on-device-fw-verify-oracle.md) | Rooted-device stock `dji_fw_verify` + fw_verify TA decrypts signed `IM*H`/`UFIE` chunks to plaintext without flashing; ZV900 `2803` and all 15 `2805` builds plus N3 `1100`/`1300` `2805` builds live-verified; G3/other-model applicability and safety bounds | ✅ ZV900 / ✅ N3 / ⚠️ G3 |
| [`root-and-security/ap-entry-surfaces.md`](ap-entry-surfaces.md) | 30+ host-reachable surfaces (adbd dual-dead on stock N3, TCP 5555 whenever adbd runs, `wifi_factory` branch dead code, mass-storage LUN = raw userdata RW, wms factory event `setenforce 0` trap), failure-class playbook | ⚠️ static |

## Research plans

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/n3-next-rw-goals.md`](n3-next-rw-goals.md) | Next RW goals (plan): OTA survival (`sys_perf` byte-identical 0900/1000, `/data`+`/blackbox` survive, `19/31` closes) and `/vendor`/UI mods (no N3 vendor persistence; `mod_sounds` first test, `display-hook` hazard) | ⚠️ plan |
| [`root-and-security/o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md) | Air-side plan for O4 Air Unit / Pro (`za530`/`za5305`): same `dji_blackbox` `19/31` RCE at dst `0x1D`, identical USB DUML pipe (`2ca3:0020` MI4 `0x04/0x85`), goggles-route fallback (`ve_air 0x82/0x86`, `s_to_p_air 0xf2`), `UFIE`/PRAK limits, first-session steps and payload list | ⚠️ plan |

[N3 removable storage observations](n3-recovery-evidence.md) cover the recovery media.
