# Adding O3 to Goggles N3 / Goggles 3 — feasibility

Question: **can a Goggles N3 (`ZV300`) be made to receive an O3 Air Unit, the way Goggles 3
(`ZV902`) can?** Short answer: G3 already can, by firmware; N3 cannot with public means,
and the limit is the firmware write path, not the radio.

Sources: `Rhys-liuliu/dji-goggles-o3-compat` (2026-11-15) and
`ggurov/dji-goggles3-display-unit` (retail v01.00.1300 analysis). ⚠️ third-party, static
plus one read-only N3 probe.

---

## 1. What each goggle supports

| Goggle | O3 Air Unit | When | Evidence |
|---|---|---|---|
| Goggles 3 (`ZV902`) | **yes** | fw `01.00.0200`, 2024-07-24 | DJI release list, parsed from Assistant's `firm_cache` JSON |
| Goggles N3 (`ZV300`) | **no** | 10 releases 2024-11 → 2026-10, none O3 | same release list |
| Goggles N3 | O4 Air Unit / Pro | fw `01.00.0300`, 2025-01-07 | same |

A common press claim says G3 added O3 in `01.00.0300`; DJI's own list puts it at
`01.00.0200`. `0300` was the Neo update. This matters because it dates the O3 code to the
July 2024 build.

The N3 instead spent a release on **O4 Air Unit / Pro** support (`0300`) and never touched
O3 in any of its ten releases.

## 2. Is the N3 hardware the limit?

No, on the evidence available:

| Point | Fact |
|---|---|
| Radio generation | N3 and G3 are the same S2/E3T generation, 2T4R dual-band |
| Bandwidth | O3 (20/40 MHz) is a subset of O4 (10/20/40/60/80 MHz) |
| Antennas | N3 has four antennas; O3 needs two |
| Result | nothing in the RF contract excludes O3 |

This is a reasonable inference from public teardowns and the O4 filings; it is not a
bench measurement. The practical conclusion is the same either way: the block is software.

## 3. Firmware container: G3 readable, N3 encrypted

Both packages are `tar → modules → IMaH → Android OTA`, with identical module IDs
(`0000` CNFG, `1403` GFSK, `2803` CPLD, `2805` main). The main module differs:

| Field | G3 `2805` | N3 `2805` |
|---|---|---|
| `type` | `ZV90` | `ZV30` |
| `enc_key` | empty | `UFIE` |
| `scramble_key` | all zero | 16 non-zero bytes |
| `auth_alg` | `3` (signature only) | `262147` |
| payload | plaintext Android OTA | ciphertext, entropy 8.00 |

The G3 image rebuilds into a browsable ext4 (1,806 entries) with
`/etc/device_table.json`, `/etc/wlm_cfg.json`, `/lib64/libwlm.so`, `/bin/dji_glasses`,
`/bin/dji_gfsk_agent`, `/lib/modules/dji_wl.ko`, and `userdebug`/`test-keys` OTA metadata.

The N3 main module is `UFIE`-encrypted with scrambling; the published `UFIE-2021-08` key
set fails on 2024+ packages (`Decrypted chunks checksum verification failed`). So the N3
system image cannot be read, let alone patched, from public material.

## 4. Where compatibility actually lives

The early O3 teardown concluded "there is no plaintext compatibility table" after scanning
the G3 `01.00.0200` image for `wm1695`, `O3AU`, `ocusync` and `airunit` and finding none.
That conclusion is **too strong**:

1. The table is numeric. Retail G3 `01.00.1300` carries
   `/system/etc/dji.json → multi_type_compatibility.multi_type_list.support_type`, a list of
   `{drone_type, sdr_id, drone_name, firmware_fold, nvram_fold}` objects. No product names
   appear, so a string scan for `O3AU` cannot find it.
2. It is version-dependent. The `01.00.0200` image predates later additions; the
   `01.00.1300` table has nine entries, including `wm1695` (a 2022-12-29 package
   `wm1695_0802_v50.00.51.50` exists, consistent with O3 Air Unit) and `wa020`
   (labelled O3-class, `drone_type 124`, `sdr_id 0x009e`).
3. The table alone is not enough. Each entry points at a firmware folder under
   `/vendor/modem_firmware/sparrow2/` and an NVRAM folder under `/cali/sdr/nvram/`.
   `dji_sdrs_agent` performs the switch with `sa_update_multi_drone_type`,
   `sa_switch_multi_firmware`, `sa_copy_fw_to_pigeon_default`,
   `sa_copy_nvram_to_cali_default`, `sa_check_nvram_integrity`, `sa_reset_modem`.
   The personality switch path is **not reversed**.

So "add O3 to N3" means: add the numeric entry, ship the matching modem firmware and NVRAM
personality, and make `dji_sdrs_agent` select it. None of that is a config edit.

The link library is not the gate either: `libwlm.so` has no product whitelist, no
`o3/o4/wm1695` strings, and `wlm_get_product_model_num` is a byte-table lookup. It opens
channels and maintains a peer list; it does not decide which aircraft is allowed.

## 5. The N3 write surface

Read-only probe of a stock N3 (`2ca3:0020`, config `rndis,mass_storage,bulk,acm`):

| Surface | Result |
|---|---|
| RNDIS `192.168.60.2` | pings; no DHCP |
| TCP 21 | `dji_ftpd` answers `220 Hello!`; anonymous/common creds → `530` |
| TCP 22/80/443/5555/5037 | closed |
| USB mass storage | SD card only |
| USB ADB interface | absent |
| Vendor bulk (interfaces 3–7) | interface 4 receives; writes on 3/5/6/7 time out |
| `GENERAL` DUML on interface 4 | one-way broadcast — `0x82` heartbeat every ~0.3 s with `zv300 gl Ver.02`; writes produce no reply and no state change |

The probe's control experiment is the important part: with no writes at all, the same two
packets arrive in 1.5 s; after writing `GENERAL/0x01`, still the same two packets. A sweep of
`GENERAL 0x00…0x30` produced only the same broadcast.

**Scope correction.** That result is about `GENERAL` on a stock unit, not about the whole
channel. Our own `19/31` RCE at dst `0x5D` does get a shell on N3 `0900`
([`../root-and-security/n3-root-and-persistence.md`](../root-and-security/n3-root-and-persistence.md)).
So a rooted N3 is not "no write path": it can write `/data` and `/vendor`, and it can run
commands as `dji_services` or `su`. What it still cannot do is write `/system`, which is
`dm-verity` mode 2 (`restart_on_corruption`) — and that is where `dji.json` and the switch
service live. Later firmware (`1000+`) also adds a metacharacter whitelist that closes the
injection itself.

### CRC correction for the probe frame

The probe document lists CRC-8 as "poly `0x07`, init `0`". The captured frame
`55 0d 04 33 …` does not match that: the header CRC is `0x33`, which is CRC-8 over
`55 0d 04` with **reflected poly `0x8C`, init `0x77`** (our parameters), and the trailing
`3c 3c` is CRC-16 over the first 11 bytes with `0x3692`/`0x8408`. Use the standard pair;
the `0x07/0` spelling will not validate a DJI frame.

## 6. The three gates

| Gate | State |
|---|---|
| 1. Obtain G3's O3 implementation | G3 firmware is readable (plaintext `2805`), but the decision logic is compiled; a stock retail G3 can get session root ADB via one DUML frame (`07/64`), so this gate is *feasible with a G3 on the bench* |
| 2. Write it into the N3 | **Stock:** no write path. **Rooted `0900`:** `/data` + `/vendor` writable, but `dji.json` and `dji_sdrs_agent` are in `/system` under `dm-verity`; the O3 modem firmware and NVRAM personality must also match N3 calibration |
| 3. Flash it | RSA signature + anti-rollback; no signed package exists for a modified N3 |

Gate 1 is open with a G3. Gate 2 is open only for the writable partitions; the table and
switch service are not among them. Gate 3 remains closed.

## 7. What would actually be required

1. **Read the N3 rootfs.** On a rooted `0900` unit this is already possible (shell as
   `dji_services`/`su`, read `/system`); the encrypted `2805` package is a separate problem
   and is not needed to inspect a live unit.
2. **The O3 personality payload.** `dji.json` entry + `sparrow2` modem firmware folder +
   `nvram` folder, matching N3 hardware calibration. First question: does the N3 already
   carry the O3 entry and folder, or only O4?
3. **A writable `/system` or an equivalent override.** `dji.json` and `dji_sdrs_agent` live
   in `/system` under `dm-verity` mode 2. A bind mount over the file, an overlay, or a
   vendor-side hook would be needed; whether the N3 kernel permits it is untested.
4. **The switch path.** Reverse `dji_sdrs_agent`'s `sa_switch_multi_firmware` and friends,
   then trigger it with the O3 personality.
5. **A signed package** that passes the N3 updater, or a way around signature and
   anti-rollback, if the change must survive a reboot.

Each is a project on its own; together they are not a weekend patch.

## 8. Practical options

| Goal | Option |
|---|---|
| Fly O3 with DJI goggles | Use Goggles 3 (supports O3 since `01.00.0200`) |
| Keep the N3 | Swap the air unit to O4 (officially supported since `01.00.0300`) |
| Research | Use a G3 as the readable reference; a rooted N3 `0900` can read its own rootfs, but the `/system` write and personality switch are unsolved |

## 9. Open questions

- Which `drone_name` is the O3 Air Unit on retail firmware: `wm1695`, `wa020`, or both
  (different SKUs)? The 2022 package date points at `wm1695`; the retail table labels
  `wa020` O3-class.
- Did G3 `01.00.0200` already carry the numeric entry under a name the early scan did not
  test?
- Is the N3 `UFIE` key set the same as G3's later sets, or a distinct per-product key?
- Can the N3's `dji_sdrs_agent` be driven over the air-side link from a rooted G3
  (goggles-as-router) without touching N3 storage?

## 10. Cross-references

- [`../root-and-security/o4-airunit-attack-plan.md`](../root-and-security/o4-airunit-attack-plan.md) — air-side root plan.
- [`../o4/o4-lite-root.md`](../o4/o4-lite-root.md) — the `19/31` handler and its firmware matrix.
- [`zv300-firmware-matrix.md`](zv300-firmware-matrix.md) — N3 release catalogue.
- [`../protocol/duml-and-duss.md`](../protocol/duml-and-duss.md) — DUML framing and CRCs.
