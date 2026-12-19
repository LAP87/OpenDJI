# N3 Config & Feature Surface Survey — 2026-12-19 (live, read-only)

Read-only survey of the N3 (ZV300/e3t) fw `01.00.0900` configuration surface from an adb root
shell (`u:r:su:s0`), 2026-12-19. Goal: find software/config-locked features (picture profiles,
RF modes, decode capabilities) that could be unlocked without firmware modification. Raw pulls
preserved at `~/goggles-backup/n3-oracles-20261219/live-survey/` (copied from
`/tmp/zv900/live-survey/` on 2026-12-19); device probe logs at
`~/goggles-backup/n3-oracles-20261219/oracle-logs/device-full-20261219/`.

---

## 1. Unit state at survey time

- Booted on **slot 2** (`androidboot.slot_suffix=2`, `slot_2.status_active=1`), `boot.mode=none`,
  fw `01.00.0900` (E3T module `10.00.59.41`, GFSK module `48.00.07.47`, hardware
  `zv300 gl Ver.02`).
- **No persistence planted**: `/data/dji` contains only stock entries (dir recreated
  2026-12-18 — the unit was deliberately cleaned to stock on 2026-12-18 and verified, see host
  notes `~/goggles-backup/n3-findings-20261218.md`); no `perma.log`, no hook dirs.
  `/blackbox/system/sys_perf/` is stock monitoring data only. On-demand root chain
  (19/31 RCE → setprop → USB cycle → adb root) re-verified working.
- `ro.boot.secure_debug=0`, `dji.goggles.mode=released`, `plt.prop.sec_red3_3_state="red3_3 state: 3"`.
- Stopped-but-startable services: `dji.network_service=0`, `dji.amt_service=0`,
  `dji.sec_service=0` (all property-gated, see
  [n3-property-gated-daemons.md](n3-property-gated-daemons.md)).

## 2. Liveview / picture settings — `/data/ms_setting.json`

```json
{"current_gnd_decode_ability": 2, "current_work_mode": 1, "lv_audio_mute": true,
 "lv_current_device_type": 1, "lv_is_enable_mctf": false, "lv_scale_percentage_setting": 100,
 "sdr_liveview_encode_type": 2, "target_encode_type_from_camera": 2}
```

- `lv_is_enable_mctf: false` — MCTF (temporal filtering) is a **config flag**, currently off.
- `current_gnd_decode_ability: 2`, `current_work_mode: 1`, `sdr_liveview_encode_type: 2` —
  decode/encode mode selectors; values are plain JSON integers (no signature on this file).
- Not live-modified during this survey (effects need a linked air unit to observe; no drone
  paired at survey time).

## 3. User-settings databases — `/data/us.db`, `/data/us_factory.db`, `/data/us_uav.db`

SQLite, single table `user_settings_kv(name TEXT PRIMARY KEY, value INTEGER)`:

- `us.db` (runtime): `geo_country_code=28`, `language=2`, `lcd_brightness=4`, `vst_mode=1`,
  `external_fc_type=1`, `otg_link_mode=0`, `virtual_lv_percent=120`, `unit_canvas_mode=2`,
  `home_position_state=1`, tutorial/hint flags.
- `us_factory.db` (factory): `geo_country_code=2`, `language=10`, `glass_mode=1`,
  `lcd_brightness=4`, `novice_guidance=1`.
- `us_uav.db`: `uav_current_product_type=140`.

**`geo_country_code` (28 runtime vs 2 factory) is *believed* to be the RF-regulation
selector** — ⚠️ **inference/hypothesis, no source verified**: no code, config or document tying
this key to CE/FCC-style band/power tables was found in this survey; that mapping is the
expected role of a country code, not a verified fact. Proof would be tracing the key's consumer
in the SDRS/radio binaries. ⚠️ **Not flipped live**: changing it is expected to alter radio
transmission parameters, and this repository keeps RF work receive-only. Documented as a
feature-unlock lever for a separately authorized RF session.

- `/data/nfz.db`: `nfz` table (uuid, source_type, area_id, level, shape, country, height,
  dis2fig, start/end time, name/data blobs) — the no-fly-zone database (contains e.g. a CTR
  area near the unit's location). Read-only surveyed.

## 4. Signed upgrade config — `/data/upgrade/zv300/zv300.cfg.sig` (3360 B)

`IM*H` v2 container (same family as firmware packages):

| Offset | Content |
|---|---|
| 0x00 | magic `IM*H`, header fields (version 2) |
| 0x28 | `PRAK` section marker |
| 0x60 | `CNFG` section marker |
| 0xE0–0x25F | 0x180-byte signature (RSA-3072 size class; PRAK key > 2021-09 is private — cannot re-sign) |
| 0x260 | **plaintext XML payload** — the upgrade plan (identical content to `/data/upgrade/unsignimgs/temp_0000.xml`, regenerated at boot) |

The XML names the module list with per-module `md5` **and** `md5_unsign`,
`antirollback="0" antirollback_ext="cn:0" enforce="0" enforce_ext="cn:0"`, and the DUSS peers
used for upgrade traffic: module 2805 `ZV300_E3T` `com_prama1="0x1c01"`
(`op_lib_name="libeagle_md_up.so"`, `is_upgrade_center="true"`), module 1403 `ZV300_GFSK`
`com_prama1="0x0e03"`. See [crypto-and-containers.md](crypto-and-containers.md) §1 and
[update-engine-repair.md](update-engine-repair.md) §3 for the verification-chain context
(L1 skippable for unsigned packages at the `dji_upgrade` layer; L2 recovery signature not
skippable).

## 5. SDRS power-management files — `/data/dji_sdrs_agent_pm_{data,hash,recovery}.txt`

Binary format, magic `34 12 cd ab` (0xabcd1234 LE) at offset 0:
- `pm_data.txt` (178 B): header, mostly zero regions, **device serial `8HAXMBF00136JX` embedded
  at offset 0x7c**, trailer `cd aa`.
- `pm_hash.txt` (26 B): magic + u32 size (0x12) + 8-byte hash + trailer.
- `pm_recovery.txt` (18 B): magic + zeros + u16 `0x0001` + trailer.

Format not yet parsed (candidate for the SDRS agent RE — power-management state for the radio).

## 6. DUSS socket baseline (dji_sec stopped)

`@/duss/mb/{0x0, 0x1704, 0x1c00, 0x1c01, 0x1c05, 0x1c06, 0x1c07, 0x1d02, 0x1f00, 0x500, 0xe03,
0xe04, 0xe07}` + `@/duss/wlm_fmsg_forward`. `0x1c04` appears only while `dji.sec_service=1`
(live-verified toggle). Peer ownership map in
[n3-duss-raw-framing.md](n3-duss-raw-framing.md) §4.

## 7. Other surveyed items

- `/data/upgrade/`: `backup/`, `debugimgs/`, `incomptb/`, `signimgs/` all empty;
  `unsignimgs/` holds only the boot-regenerated `temp_0000.xml`; `zv300/` holds `zv300.cfg.sig`.
- `/data/dji/cfg/`: `top.cfg` (0 B, touched at boot), `debug_log`, `media_created` (0 B).
- `/data/sysmode/`: `sysmode_restore_file.json` (`{"state_val":"0","scene":"active"}`),
  `ac103_disable_shutdown` (0 B marker), `total_use_time`.
- `/data/upgrade/device_info.json`: module versions + backup package list
  (`zv300_2805_v10.00.59.41_20260325.ar0.pro.fw.sig` 222053376 B md5 `72222ff6…`,
  `zv300_1403_v48.00.07.47_20260113.pro.fw.sig` 88128 B md5 `7ff6a345…`).
- `/data/glasses_statistics.json`: `glasses_boot_cnt: 841`, `motor_start_cnt: 393`.

## 8. Assessment

The config-locked feature surface on stock fw 0900 is thinner than expected: picture/liveview
modes are plain JSON integers in `/data/ms_setting.json` (no signature), user settings are a
plain SQLite KV store, and the putative RF-relevant selector (`geo_country_code` — inference,
see §3) sits in the same unprotected store. The heavy gating (secure debug, keyrepo, licenses,
flyctrl filter) lives in the TA state, not in these files — see
[n3-live-oracles-2026-12-19.md](n3-live-oracles-2026-12-19.md) for what the TA oracles actually
returned (all license/lock state reads returned zeros = nothing provisioned on this unit).
