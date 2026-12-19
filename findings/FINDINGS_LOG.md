# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-19 (live session)

| Finding | Status | Source |
|---|---|---|
| **TA2 cmd 2 `fw_util_verify_load2ion` is a live sealed-container verify oracle** (raw invokes from adb root, `LOGIN_PUBLIC`): genuine TA containers ret=0 (both `djita`/`teeta` name bindings), payload tamper ret=-13, name mismatch ret=-4, bad magic ret=-1; sampled buffer regions zeroed after verify (failure runs also zeroed; sampled regions only — no secure-memory conclusion; verdict oracle stands). Vendor ION ABI solved live: ALLOC `0xc0204900`→handle, SHARE `0xc0084904`→fd, REGISTER_FD `0xc018a408` fd-only arg with positive-rc success. **AMT cmd 61/62 RPMB-clear chain live**: cmd 61 (fourcc `CBPR` `0x52504243`, output size exactly `0x68`) returns a **deterministic, replayable 104-byte clear-request** embedding chip SN + device serial + 32-byte MAC; cmd 62 verifies the 0xb9-byte peer response (return code `0xffff0007` observed; stage interpretation is a hypothesis). **Property-gated root daemon live-confirmed**: `setprop dji.sec_service 1` starts `dji_sec` (DUSS socket `@/duss/mb/0x1c04` toggles with the property); DUSS = abstract unix sockets `@/duss/mb/<peer-id>`. adb root re-entry after reboot scripted (`tools/root/n3_reentry.sh`: RCE → setprop → USB config cycle → `adb root` = `u:r:su:s0`). OP-TEE RPC hazard: invokes needing a supplicant block in D-state `optee_handle_rpc`; starting `/system/bin/tee-supplicant` from the RCE domain with pending RPCs coincided with a device reboot. | ✅ live (N3 `fw 0900`, 2026-12-19) | [n3-tee-fw-verify-ta.md](root-and-security/n3-tee-fw-verify-ta.md), [n3-tee-amt-ta.md](root-and-security/n3-tee-amt-ta.md) §3.3, [n3-property-gated-daemons.md](root-and-security/n3-property-gated-daemons.md) §0, [log](log/2026-12-19.md) |
| **Cmd 24 `pkcs12_parse` extracts the device X.509 certificate from the password-protected `device.p12` without the password** (TA-side parse oracle; subject `O=zv300, CN=<board id>`, `DC=<serial>`, issuer `WM CA, O=DJI WM`, RSA-2048; private key not returned). **Cmd 48 `cloud_get_device_secret` = live per-call derivative oracle** (fresh nonce+value per call, all types accepted). State reads live: cmd 93/95 (lock/license — zeros, nothing provisioned), 42, 2 (verdict oracle), 33 (state-gated), 97/115/38 exist; cmds 20/21/22 identical to invalid-id control (almost certainly non-existent); 11/54/63/34/25/9/94 still bad-params. **DUSS raw framing reversed** (24-byte Logic header, magic `0xDEAD1221`, peer map); raw send from `su:s0` EACCES-blocked (sepolicy), **but host→dji_sec chain LIVE-PROVEN via DUML `00/89` event shell** (receivers 0x1F/0x5D, `target_machine=0x0` required; cmd_id sweep: cid=0x36 = sec_comm dispatcher log-confirmed, subcmd 6 = cert dispatcher @ 0x2a070). Config survey: picture modes are plain JSON in `ms_setting.json`, `geo_country_code` (believed RF selector — inference) in unprotected SQLite, `zv300.cfg.sig` = IM*H v2 with plaintext XML at 0x260. Permaroot ranked: `ro.boot.init_rc` hook (live-proven 12-18) + init-domain rc setprop → TCP adb root at every cold boot. | ✅ live + ⚠️ static + ❌ scoped negative (N3 `fw 0900`, 2026-12-19) | [n3-live-oracles-2026-12-19.md](root-and-security/n3-live-oracles-2026-12-19.md), [n3-duss-raw-framing.md](root-and-security/n3-duss-raw-framing.md), [n3-config-survey-2026-12-19.md](root-and-security/n3-config-survey-2026-12-19.md), [log](log/2026-12-19.md) |

## 2026-12-19 (offline RE)

> **Superseded same day by the live session above** (ION ALLOC live-solved as `0xc0204900`, AMT fourcc live-solved as `CBPR` `0x52504243`, TA2 cmd 2 verify and AMT cmd 61/62 live-proven, property-daemon toggle live-confirmed). Rows below are the historical offline-RE record.

| Finding | Status | Source |
|---|---|---|
| Second N3 trustlet TA2 `09db16c0-873b-4fed-b87ea5d2b86293a2` (client `libfw_util_ca.so`, `LOGIN_PUBLIC`) mapped offline; cmd 2 `fw_util_verify_load2ion` contract fully decoded — fd-registered ION shm with the whole `IM*H` container (vendor ION ABI initially decoded as `0xc0204901` — live-solved as `0xc0204900`; heap mask 4), 32 B name shm from header `+0x40`, chunk fourcc from `+0xc0`; caller returns the ION buffer on `ret=0` → **sealed-container decrypt-in-place oracle candidate** (TA files, UFIE `1100+`, O4 `dsp`/`l1c`). cmd 2 is used by `libduml_frwk.so` (`duss_bb_load_encrypt_json` — DUML path), `libapuapi.so`, `dsp_dma_test` (cmd 1 via `dji_fw_load_file`). `IM*H` name/chunk-descriptor layout pinned; paramTypes `|0x8` = registered-shm rule re-decodes all AMT layouts (cmd 61 fourcc initially guessed `CBRR` — live-solved as `CBPR` `0x52504243`). Tool `tools/root/tee_probe2.c` built, qemu dry-run-verified, live batch staged — **live invoke since performed (see live session above)**. | ⚠️ static + host dry run at the time; live since performed | [n3-tee-fw-verify-ta.md](root-and-security/n3-tee-fw-verify-ta.md), [log](log/2026-12-19.md) |
| **Property-gated root daemons (new vector class):** init rc files define `disabled` `user root` services started by properties (`dji.sec_service`→`dji_sec` SEC daemon with `sec_cmd_*` DUSS handlers incl. `rpmb_clear`/anti-rollback, `dji.amt_service`, `dji.upgrade_service`→`dji_upgrade` with `/cache/ota.zip` unsigned-package config state enable, blackbox/configstore/media_player, root dbus). Shipped sepolicy lets the adb root shell (`su`) set `system_prop` (`dji.*`) and `ctl_default_prop` (`ctl.*`) → `setprop dji.sec_service 1` starts the `dji_sec` endpoint (**live-confirmed same day — see live session above**). `libdji_secure.so` maps the client surface (555 defined exported symbols; 722 dynsym entries incl. 167 undefined imports): anti-rollback setters, A1006 I2C auth chip + raw `duss_hal_i2c_write`, SSD bind flow, `duss_event_send_sync`; `dev_info_enable_uart()` = product-dispatched `busybox devmem` physical register writes on the `0xf0a41000` block (pigeon/e1e/eagle; e3t no-op) — hardware UART-enable vector on G2; `dev_info_reload_sepolicy()` = `setprop selinux.reload_policy 1`. AMT cmd 61/62 RPMB-clear chain decoded (fourcc initially `CBRR` — live-solved `CBPR` `0x52504243`; chain since live-proven, see live session above). | ⚠️ static at the time; live-confirmed same day | [n3-property-gated-daemons.md](root-and-security/n3-property-gated-daemons.md), [log](log/2026-12-19.md) |

## 2026-12-19 (N3 analog video, offline replay)

| Finding | Status | Source |
|---|---|---|
| **N3-01H closed: the three fields lost at synthetic DMA boundaries are attributed to the daemon's unknown-gap marker meeting the decoder's field gate, not to reception or publication.** Same 15,375,360-byte fixture (`sha256 0cc7f341…`): contiguous intake publishes 59 fields, every field 240 decoded rows; cut into 1.5 MB windows it publishes 56. All 60 V-sync edges land on identical sample positions in both runs (reception excluded) and `fields == published` with `id_errors=0` (publish gate excluded). `begin_ap8_window()` bumps the push sequence with no samples, `fm_cvbs_gap()` takes its `missing == 0` reset branch (`fm_cvbs_reset_line()`), so the field ending at the next V-sync is only as long as the samples left in the window and the gate `cur_line > 100 && rows_last_field` drops it. Nine boundaries hit nine fields: six published with the top 7–125 rows held (correctly placed bottom rows from `place_staged()`), three rejected at 82, 45 and 9 lines with 78, 42 and 6 decoded rows. Mutating `cur_line > 100` to `> 0` publishes 59, proving the gate is the rejection site. Fix landed is attribution, not repair: `fields_rejected_short`/`fields_rejected_empty` counters with the invariant `fields + short + empty == vsync_count`, so a live run can tell "window cut the field" from "the stream lost samples silently". Carrying the phase was rejected — the AP8 route has no missing-sample count. | ⚠️ REPLAY (host + AArch64 QEMU) + STATIC | [n3-video-boundary-gap.md](sdr/n3-video-boundary-gap.md), [log](log/2026-12-19.md) |

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| Raw `/dev/tee0` TEE client from adb root (`LOGIN_PUBLIC`, no auth) drives the N3 AMT trustlet `e91c9402-64a0-470f-88e7-bf5d3c606b6a`; vendor quirks solved (SHM_ALLOC returns mappable fd; TA requires `num_params=4`/`ATTR_NONE` padding). ~30 TA commands mapped (unrd RW, RPMB key inject, keyrepo, key derivation, flyctrl filter, eFuse, secure-debug/RPMB-clear message flows). Live: anti-rollback `0xdc610000` (counter 0), flyctrl-filter gate is client-side only (cmd 87 `ret=0` with `sec_debug_state=0`), log/ADSB key-derivation oracle (32-byte keys), `amt_test_cmd` full 7-command CLI, `/vendor/ta` + `/factory_data` readable (TA containers sealed under all 6 public TBIE keys; `device.p12` password-protected). Scoped negative: `/proc/cmdline` bind-mount override denied (SELinux). Tool: `tools/root/tee_probe.c`. | ✅ live (N3 `fw 0900`, 2026-12-18) + ⚠️ static | [n3-tee-amt-ta.md](root-and-security/n3-tee-amt-ta.md), [log](log/2026-12-16-to-18.md) |

## 2026-12-17

| Finding | Status | Source |
|---|---|---|
| G2 rooted over ADB (correct `[len][name]` SSID framing; DUML `reboot` works, no manual power cycle; returns as `2ca3:0021` with ADB `uid=0`; `e3t_zv900` Android 9 userdebug, 3xA55, PREEMPT_RT kernel). Its Pigeon X450/X451 DSP pair carries the O4 ground-side modem (sync/channel-est + MIMO demod); numerology cluster FFT 128-4096 cross-validated on N3 Sparrow2 (64-8192). Bandwidth rides as an index through tables. | LIVE root + STATIC images | [ZV900 recon §2b](root-and-security/zv900-goggles2-recon.md), [Pigeon O4 PHY](o4/pigeon-o4-phy.md) |

## 2026-12-16

| Finding | Status | Source |
|---|---|---|
| The N3 0900 image and G3 1600 share vector stubs. The G2 X164 spot check also supports CEVA-X. Custom DSP demodulation remains unverified. | ⚠️ Archived image and offline comparisons | [DSP verification](dsp/n3-live-verification.md) |
| A continuous NTSC fixture produced 59 publications. Declaring unknown DMA gaps on identical bytes reduced this to 56. No duplicated field IDs in 18 emulated ARM runs. **Explained 12-19:** the three losses are the field gate (`cur_line > 100`) firing on fields that the marker truncated, one per mid-field window boundary — [DMA boundary gap](sdr/n3-video-boundary-gap.md). | ⚠️ Offline | [N3-01F/G](sdr/n3-bench.md) |
| The earlier N3 RAM replay averaged 59.943 fields/s but missed 212 of 1,799 deadlines. Four simultaneous analog inputs remain unconfirmed. | ⚠️ Device replay and stored windows | [Cadence](sdr/n3-analog-cadence.md), [antenna evidence](sdr/antenna-paths-and-combos.md) |
| The G3 scheduling experiment improved several counters without a visible picture gain. | ⚠️ External G3 test | [Receive cycle](sdr/analog-receive-cycle.md) |

## Earlier observations

- [19 December 2026](log/2026-12-19.md)
- [16–18 December 2026](log/2026-12-16-to-18.md)
- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
