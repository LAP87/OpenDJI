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
| [`root-and-security/n3-operational-hazards.md`](n3-operational-hazards.md) | Operational hazard register & brick-risk evaluation (gates write experiments per AGENTS.md §1): RPMB/anti-rollback/license/efuse/boot-write hazards with evidence and recovery paths, observed transport incidents + RCE re-entry recovery, standing rules, recovery capability summary | ⚠️ working document (tracks R5–R9 merged 2026-12-19) |
| [`root-and-security/n3-oracle-exhaustion-2026-12-19.md`](n3-oracle-exhaustion-2026-12-19.md) | Oracle exhaustion campaign: 152 derivative-oracle pairs analyzed (structure, entropy, ~100 derivation constructions, 1.9M timestamp candidates, uniformity chi2=269/255 — keyed unknown-key derivation, no hits); cmd 24 output-window exhaustion (cert only); cmd 25 signing campaign (28 attempts, priming discovery: cmd 24 changes persistent TA state, error evolves 0xffff1000→0xffff0006; DUSS path closed via B0 probe); cmd 26 non-discriminating; state-read oracles exhausted by unprovisioned unit state (keyrepo ver 0, cert list NULL); read-only identifier dumps | ✅ campaign complete for this unit/state |

## Research plans

| Document | Summary | Status |
|---|---|---|
| [`root-and-security/n3-next-rw-goals.md`](n3-next-rw-goals.md) | Next RW goals (plan): OTA survival (`sys_perf` byte-identical 0900/1000, `/data`+`/blackbox` survive, `19/31` closes) and `/vendor`/UI mods (no N3 vendor persistence; `mod_sounds` first test, `display-hook` hazard) | ⚠️ plan |
| [`root-and-security/o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md) | Air-side plan for O4 Air Unit / Pro (`za530`/`za5305`): same `dji_blackbox` `19/31` RCE at dst `0x1D`, identical USB DUML pipe (`2ca3:0020` MI4 `0x04/0x85`), goggles-route fallback (`ve_air 0x82/0x86`, `s_to_p_air 0xf2`), `UFIE`/PRAK limits, first-session steps and payload list | ⚠️ plan |

[N3 removable storage observations](n3-recovery-evidence.md) cover the recovery media.
