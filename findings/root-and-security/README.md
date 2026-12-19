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
| [`root-and-security/n3-permaroot-hunt.md`](n3-permaroot-hunt.md) | Perma-root sweep: `swarm_md_upgrade_task` (`dji_sys`, root, unzips+execs `/blackbox/system/md_upgrade.zip`), `agent_internal_script_upgrade` (`/data/upgrade/temp.zip`), hardcoded FTP creds, no init-service exec from writable paths | ⚠️ static |
| [`root-and-security/n3-duss-event-self-helper.md`](n3-duss-event-self-helper.md) | In-process `duss_event_send_self` helper for the self-host `0x54/0x30` event: 4-byte `bl` patch at `libduml_frwk.so` `0x1a850c` (`0x97ffaf75` → `0x97ffb769`), freestanding aarch64 `odji_patch_bl`, word-checked patch/restore via `dji_services`; not live-tested | ⚠️ offline build |

## System services and formats

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/selinux-and-injection.md`](selinux-and-injection.md) | `su:s0` vs `dji_services` vs `init` boundaries, two-domain `/vendor` push, `unrd_flush` / `allowx` gating, `dcs_server` live behavior, reflective ELF64 loader | ✅ / ⚠️ |
| [`root-and-security/crypto-and-containers.md`](crypto-and-containers.md) | `IM*H` v2, `UFIE` encryption in `1100+`, `TBIE/TKIE` Sparrow2 containers, `flight_record` v14 XOR decode, `dji_ftpd` & keychain | ⚠️ |
| [`root-and-security/n3-tee-amt-ta.md`](n3-tee-amt-ta.md) | Raw `/dev/tee0` client from adb root (`LOGIN_PUBLIC`), AMT TA command map (~30 cmds), live anti-rollback read `0xdc610000`, flyctrl-filter gate client-side only, log/ADSB key-derivation oracle, **`amt_test_cmd` full 7-command CLI, `/vendor/ta` + `/factory_data` readable, cmd 61/62 RPMB-clear chain LIVE: deterministic 104-byte clear-request (fourcc `CBPR`, size `0x68`) embedding chip SN + device serial + 32-byte MAC — replayable; cmd 62 verify oracle distinguishes message stages**, tool: `tools/root/tee_probe.c` | ✅ live (N3 `fw 0900`, 2026-12-18/19) / ⚠️ static |
| [`root-and-security/n3-tee-fw-verify-ta.md`](n3-tee-fw-verify-ta.md) | Second trustlet TA2 `09db16c0-…` (client `libfw_util_ca.so`, `LOGIN_PUBLIC`): cmd 2 `fw_util_verify_load2ion` is a **live verify oracle** — genuine TA containers ret=0, payload tamper ret=-13, name mismatch ret=-4, bad magic ret=-1; sampled buffer regions zeroed after verify (also on failure returns; sampled regions only — no secure-memory conclusion; verdict oracle stands). Vendor ION ABI solved live: ALLOC `0xc0204900`→handle, SHARE `0xc0084904`→fd, mmap OK, REGISTER_FD `0xc018a408` fd-only arg (positive rc = success). Used by `libduml_frwk.so` (`duss_bb_load_encrypt_json`), `libapuapi.so`, `dsp_dma_test`; tool: `tools/root/tee_probe2.c` | ✅ live (N3 `fw 0900`, 2026-12-19) |
| [`root-and-security/n3-property-gated-daemons.md`](n3-property-gated-daemons.md) | Property-gated **root** daemons — **live-confirmed**: `setprop dji.sec_service 1` from adb root brings up the `dji_sec` DUSS endpoint (socket `@/duss/mb/0x1c04` appears/disappears with the toggle; `ps` is domain-restricted so the socket is the proof). DUSS = abstract unix sockets `@/duss/mb/<peer-id>` (0x1c00–0x1c07, 0x1f00, 0xe03…). `dji_sec` `sec_cmd_*` handler families (rpmb_clear, dbg, act, dp, ssd, dc_clean); `libdji_secure.so` 555-defined-export surface map (722 dynsym entries incl. 167 undefined imports) (anti_rs setters, A1006 I2C auth chip + raw `duss_hal_i2c_write`, SSD bind, lock_license); `dev_info_enable_uart` = product-dispatched `busybox devmem` writes (pigeon/e1e/eagle; e3t block unmapped — Bus error live) | ✅ live (dji_sec toggle) + ⚠️ static (rest) |
| [`root-and-security/ap-entry-surfaces.md`](ap-entry-surfaces.md) | 30+ host-reachable surfaces (adbd dual-dead on stock N3, TCP 5555 whenever adbd runs, `wifi_factory` branch dead code, mass-storage LUN = raw userdata RW, wms factory event `setenforce 0` trap), failure-class playbook | ⚠️ static |
| [`root-and-security/n3-live-oracles-2026-12-19.md`](n3-live-oracles-2026-12-19.md) | **Cmd 24 `pkcs12_parse` extracts the device X.509 certificate from the password-protected `device.p12` without the password** (TA-side oracle; `O=zv300, CN=<board id>`, `DC=<serial>`, issuer `WM CA`, RSA-2048; private key not returned). Cmd 48 `cloud_get_device_secret` = live per-call derivative oracle. State reads live (93/95/42/2/33/97/115/38); controls indicate 20/21/22 almost certainly non-existent; 11/54/63/34/25/9/94 still bad-params | ✅ live (N3 `fw 0900`, 2026-12-19) |
| [`root-and-security/n3-duss-raw-framing.md`](n3-duss-raw-framing.md) | DUSS raw socket level reversed: `@/duss/mb/0x<host>` abstract datagram sockets, 24-byte "Logic" header (magic `0xDEAD1221`), protocol table @ `0x271898`, built-in command table @ `0x272718`, peer map. Raw send from `su:s0` EACCES-blocked (sepolicy), **but host→dji_sec chain LIVE-PROVEN via DUML `00/89` event shell** (receivers 0x1F/0x5D; `msg_send target_machine=0x0 host_id=0x1c04 cmd_id=0x<C> data=0x..`; cmd_id sweep: cid=0x36 = sec_comm dispatcher log-confirmed, 0x0e→161B, 0xe1→39B responses; subcmd 4 = network/cert dispatcher — numbering binary-verified and live-confirmed via selector 0x20 device-secret oracle (167 B, fresh per call)). Tool: `tools/root/duss_probe.c` | ✅ live chain + ⚠️ static + ❌ scoped negative |
| [`root-and-security/n3-config-survey-2026-12-19.md`](n3-config-survey-2026-12-19.md) | Read-only config/feature survey: picture/liveview modes = plain JSON in `/data/ms_setting.json` (`lv_is_enable_mctf`, decode ability, encode types); `us*.db` = plain SQLite KV incl. **`geo_country_code` — believed RF-regulation selector (inference, not flipped)**; `zv300.cfg.sig` = `IM*H` v2 (header 0xE0 + 0x180 sig + plaintext XML @ 0x260) with upgrade peers 0x1c01/0xe03; SDRS pm binary format; unit verified clean stock (no persistence planted) | ✅ live (read-only, 2026-12-19) |
| [`root-and-security/n3-operational-hazards.md`](n3-operational-hazards.md) | Operational hazard register & brick-risk evaluation (gates write experiments per AGENTS.md §1): RPMB/anti-rollback/license/efuse/boot-write hazards with evidence and recovery paths, observed transport incidents + RCE re-entry recovery, standing rules, recovery capability summary | ⚠️ working document (tracks R5–R9 pending) |

## Exploration sweep — 24 tracks (2026-12-19)

Offline/static and read-only live mapping pass over the remaining open surfaces. Reports are scoped and labelled per [reading the evidence](../README.md#reading-the-evidence); no device mutations were made.

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/n3-explore-duss-shell-subcommands.md`](n3-explore-duss-shell-subcommands.md) | T01: all nine `00/89` shell subcommands (`dump`, `ping`, `log`, `stat`, `capture`, `asym_ping`, `trans_heartbeat`, `async_ping`, `route_control`); read-only vs state-changing/hazardous; static bugs (`log --v1` stack free, `capture --add` overflow) | ⚠️ static + preserved live |
| [`root-and-security/n3-explore-duss-peers.md`](n3-explore-duss-peers.md) | T02: all local DUSS peers/owners, handler tables for 11 peer binaries, `00/89` reachability, `0x1d02→0x0000→0x1c01` pivot hypothesis | ⚠️ static + live inventory |
| [`root-and-security/n3-explore-duss-cert-handlers.md`](n3-explore-duss-cert-handlers.md) | T03: cert dispatcher `0x2a070` selector map/layouts, cert store/IDs, read-only enumeration recipes, RSA-sign risk, read-only cmd map, `dji_amt` `0x1c02` cmd `0x36` | ⚠️ static + replay |
| [`root-and-security/n3-explore-duss-state-audit.md`](n3-explore-duss-state-audit.md) | T04/R8/R9: sweep left no state-changing path hit; `[SEC comm]` log stoppage root cause is `cid=0xfa` `duss_event_log_control` clearing the DUSS log flag | ✅ live/static |
| [`root-and-security/n3-explore-recovery-gaps.md`](n3-explore-recovery-gaps.md) | T05/R5: no verified AP brick recovery; `safe_restore` G5/G9/G6 gate defects and 13/16 test failures; `n3_rescue` broken hooks; recovery runbook | ⚠️/❌ live checks |
| [`root-and-security/n3-explore-ta-remaining.md`](n3-explore-ta-remaining.md) | T06: TA2 cmd 1/4/5/6 contracts, TA1 unresolved layouts/sizes, cmd 48/DUSS-selector-20 analysis, probe patch needs | ⚠️ static |
| [`root-and-security/n3-explore-optee-supplicant.md`](n3-explore-optee-supplicant.md) | T07: tee-supplicant RPC services, device/SELinux labels, kernel TEE ioctls, CVE applicability (incl. CVE-2025-21871/H9), clean-start plan | ⚠️ static + live inventory |
| [`root-and-security/n3-explore-ota-1000.md`](n3-explore-ota-1000.md) | T08: slot_1/fw-1000 verification, 0900 vs 1000 security deltas, rndis IP trap, NO-GO G0–G7 rehearsal/rollback runbook | ✅/⚠️ offline only |
| [`root-and-security/n3-explore-permaroot-writepaths.md`](n3-explore-permaroot-writepaths.md) | T09: permaroot/writable-path plan and risk analysis, init_rc hook separation, `mod_sounds`/upgrade_test/vendor paths, P0–P8 gates | ⚠️ static + live baseline |
| [`root-and-security/n3-explore-selfhelper-bootrestore.md`](n3-explore-selfhelper-bootrestore.md) | T10: `odji_patch_bl` target correction (00/8a report send), two-hop `00/89` pivot plan, boot0/1 restore gaps, recovery-L2 `/res/keys` identified | ⚠️ static |
| [`root-and-security/n3-explore-fw1300-ufie.md`](n3-explore-fw1300-ufie.md) | T11: fw1300 readable vs sealed inventory, offline key verifier, GPU p12 search negative, ZV900 anti-rollback static correction | ⚠️ static/offline |
| [`root-and-security/n3-explore-o4-airunit.md`](n3-explore-o4-airunit.md) | T12: O4 Air Unit/Pro offline inventory, module/host IDs and routing, tooling audit, `l1c_bllk.bin`/bw_code 7 correction, first-bench plan | ⚠️ static plan |
| [`root-and-security/n3-explore-g3-g2-port.md`](n3-explore-g3-g2-port.md) | T13: G3/ZV902 firmware-matrix gap and static N3 porting map; G2 build correction (19109/10.00.81.84), `dev_info_enable_uart` gating | ⚠️ static |
| [`root-and-security/n3-explore-sdr-bench.md`](n3-explore-sdr-bench.md) | T14: 13 SDR/radio bench tracks consolidated with status corrections and receive-only prioritized queue | ⚠️ plan/host tests |
| [`root-and-security/n3-explore-display-dvr.md`](n3-explore-display-dvr.md) | T15: DVR design-only gap, shm-canvas live G3, display-hook/DISABLED paths, UI mods, G2 media/gallery/cadence | ✅/⚠️ |
| [`root-and-security/n3-explore-dsp-loader.md`](n3-explore-dsp-loader.md) | T16: DSP `.cells` count, stock loader record at `0x73340000`, address-map reconciliation, quiet-ring overwrite warning, IPC/ABI gaps | ⚠️ static |
| [`root-and-security/n3-explore-tx-emissions.md`](n3-explore-tx-emissions.md) | T17: TXDFE bring-up/2.4 GHz/emissions-audit plan, L1C TXDMA/descriptor/band-table analysis, P0–P4 gates (planning only; receive-only policy) | ⚠️ static/plan |
| [`root-and-security/n3-explore-a1006.md`](n3-explore-a1006.md) | T18: A1006/A100x I2C driver/chip-object map (addr `0x50`, cert `0x0200`, ID `0x0310`), SSD-bind role, product gating and N3 absence survey | ⚠️ static + live |
| [`root-and-security/n3-explore-tee-clients.md`](n3-explore-tee-clients.md) | T19: new trustlets TA3 (`ad09a153-…` ADS-B/AES-CCM in `libadsb_util.so`) and TA4 (`b1183fe7-…` passcode in `libsec_util.so`); Keymaster/Gatekeeper/DRM gap map | ⚠️ static |
| [`root-and-security/n3-explore-local-ipc.md`](n3-explore-local-ipc.md) | T20: Unix sockets, SysV shm `0xDA000000`/`0xDA000101`, `/dev/wlm_shm*` `0xbeef` protocol, `/tmp/ewplatform-cmd-*`, binder, dbus status, SELinux asymmetry | ✅ live/static |
| [`root-and-security/n3-explore-config-parsers.md`](n3-explore-config-parsers.md) | T21: config/parser attack surface: `dji_network` unbounded `memcpy`, `libduml_frwk` config stack overflow, `dji_config_store` tar traversal, `dji_amt` `/tmp` symlink/TOCTOU, upgrade shell paths | ⚠️ static |
| [`root-and-security/n3-explore-kernel-surface.md`](n3-explore-kernel-surface.md) | T22: kernel config from `kheaders.ko`, `/dev` label collapse to `device:s0` with broad `su` rw/ioctl, UAPI ioctl inventory, CVE candidates | ✅ live/static |
| [`root-and-security/n3-explore-hardware-faults.md`](n3-explore-hardware-faults.md) | T23: AP UART/tty mapping, CoreSight/debug status, eMMC/boot partitions/RPMB, TZASC 70 MiB carve-outs, workbench-only list | ✅ live/static |
| [`root-and-security/n3-explore-bench-book.md`](n3-explore-bench-book.md) | T24: evidence-label/process audit, 16 stale/superseded items, missing raw logs, hygiene and flow-index drift, 35-row claim→evidence matrix, manifest/validator proposal | ⚠️ audit |

## Research plans

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/n3-next-rw-goals.md`](n3-next-rw-goals.md) | Next RW goals (plan): OTA survival (`sys_perf` byte-identical 0900/1000, `/data`+`/blackbox` survive, `19/31` closes) and `/vendor`/UI mods (no N3 vendor persistence; `mod_sounds` first test, `display-hook` hazard) | ⚠️ plan |
| [`root-and-security/o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md) | Air-side plan for O4 Air Unit / Pro (`za530`/`za5305`): same `dji_blackbox` `19/31` RCE at dst `0x1D`, identical USB DUML pipe (`2ca3:0020` MI4 `0x04/0x85`), goggles-route fallback (`ve_air 0x82/0x86`, `s_to_p_air 0xf2`), `UFIE`/PRAK limits, first-session steps and payload list | ⚠️ plan |

[N3 removable storage observations](n3-recovery-evidence.md) cover the recovery media.
