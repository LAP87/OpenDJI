# Cross-device static coverage audit (X1)

[Firmware index](README.md) · [All findings](../README.md) · [N3 remaining tracks](n3-remaining-tracks.md)

| Field | Value |
|---|---|
| Scope | X1 cross-device static/offline inventory: G2/ZV900 (15 builds), O4 Air Unit / O4 Air Unit Pro and SDR Transmission 2 (`DT501`), G3 `1400`/`1600` leftovers, O3 compatibility and controllers |
| Date | 2026-12-25 |
| Method | **STATIC** read-only inspection of local plaintext trees, DTs/configs, Ghidra indexes and local reference archives; no ADB, USB, RF, optical or hardware access; no device, card, partition or firmware writes |
| Evidence labels | **STATIC** = local code/config/plaintext analysis; **EXTERNAL** = third-party or prior research, including bundled local reference archives; **LIVE** = previous local hardware evidence cited from existing pages and not re-run here; **HYPOTHESIS** = untested |

Local reference archives are cited by repository/kit name only. They are external
or prior research, not new OpenDJI live measurements, and are kept separate from
the local ZV300/ZV900/ZV902 plaintext trees and packages.

## 1. G2 / ZV900 (15 public builds)

### 1.1 Artifact inventory and identities

**STATIC** inventory of the local ZV900 archive (`01.01.0000`–`01.15.0000`):

- All 15 package `.bin` files, matching `manifest.tsv` SHA-256 values, all 15
  `*.cfg.sig` XML configs and all 15 `2805`/`2803` module files are present; see
  [ZV900 matrix](zv900-firmware-matrix.md) for package sizes/hashes and the
  `PRAK`/`UFIE` containment details.
- All 15 builds have plaintext `slot2/system` + `slot2/vendor` trees and a
  decrypted Pigeon snapshot with 320 files in `normal_LRFS.rootfs`
  (`normal_LRFS.rootfs/system/build.prop`, `sepolicy`, init files, raw
  `normal_KERN`/`normal_LRFS`/`normal_TZOS`/`normal_LDTB`). The global Ghidra
  index covers all 15 builds: 2,270 unique ELF hashes, 54 raw Pigeon variants,
  2,158,445 ELF function rows and 389,714 raw function rows.
- **Missing from the per-build extracted tree:** `normal_vmlinux.bin` is absent
  for `01.10.0000` and `01.12.0000` under `plaintext/<build>/extracted/pigeon/`
  while present for the other 13 builds; the same two kernels exist in the
  dedicated live dumps (`g2_ap_slot1` for `01.10`, `g2_ap_full` for `01.12`).
  Both were included in the global Ghidra raw index. No public package contains
  plaintext ELF or ext4 payloads (`\x7fELF` = 0 across all 15).

| Formal | AP incremental | AP `ro.dji.build.version` | Pigeon `dji.build.version` | AP build date | Pigeon kernel release |
|---|---:|---|---|---|---|
| `01.01.0000` | 3350 | 10.01.27.52 | 10.01.27.52 | 2022-08-18 | `4.9.130-rt125-gf1381a310fa0` |
| `01.02.0000` | 4463 | 10.00.50.55 | 10.00.50.55 | 2022-11-10 | `4.9.130-rt125-g022392615a47` |
| `01.03.0000` | 866 | 10.00.60.36 | 10.00.60.36 | 2022-12-05 | `4.9.130-rt125-gc5dcdb305e4b` |
| `01.04.0000` | 906 | 10.00.60.48 | 10.00.60.48 | 2023-01-04 | `4.9.130-rt125-gc5dcdb305e4b` |
| `01.05.0000` | 6165 | 10.00.70.96 | 10.00.70.96 | 2023-03-16 | `4.9.130-rt125-gb7bfbe02f225` |
| `01.06.0000` | 1073 | 10.05.00.78 | 10.05.00.78 | 2023-04-21 | `4.9.130-rt125-ge640f0b4` |
| `01.07.0000` | 7856 | 10.05.72.11 | 10.05.72.11 | 2023-06-27 | `4.9.130-rt125-gae54df8d` |
| `01.08.0000` | 9261 | 10.00.74.76 | 10.00.74.76 | 2023-09-19 | `4.9.130-rt125-g02db3ec2` |
| `01.09.0000` | 10909 | 10.05.75.27 | 10.05.75.27 | 2023-12-21 | `4.9.130-rt125-g7603def9` |
| `01.10.0000` | 13472 | 10.00.79.45 | 10.00.79.45 | 2024-05-16 | `4.9.130-rt125-g7603def9` (dedicated dump) |
| `01.11.0000` | 18089 | 10.00.81.54 | 10.00.81.54 | 2024-12-24 | `4.9.130-rt125-gcc9451ce` |
| `01.12.0000` | 19109 | 10.00.81.84 | **10.00.81.85** | 2025-02-26 | `4.9.130-rt125-gcc9451ceb` (dedicated dump) |
| `01.13.0000` | 31972 | 10.00.81.94 | 10.00.81.94 | 2026-06-05 | `4.9.130-rt125-gcc9451ce` |
| `01.14.0000` | 35332 | 10.00.81.97 | 10.00.81.97 | 2026-08-11 | `4.9.130-rt125-gcc9451ce` |
| `01.15.0000` | 39158 | 10.00.81.98 | 10.00.81.98 | 2026-11-02 | `4.9.130-rt125-gcc9451ce` |

All 15 AP builds report the same product/platform (`e3t_zv900`, model
`Android NATIVE on E3T zv900`, board `evb2`), `userdebug`, `test-keys`,
`ro.debuggable=1` (via `system/etc/prop.default`), and all contain
`/system/xbin/su`, `/system/bin/dji_fw_verify`, `/system/xbin/dji_update_engine`
and `adbd`. Only `01.12.0000` has a Pigeon build string one patch digit above the
AP build string (`10.00.81.85` vs `10.00.81.84`); keep AP/Pigeon identities
separate.

### 1.2 Config and security differences closed offline

**STATIC**, hashes computed across all 15 extracted `slot2` trees:

- **Byte-identical across all 15:** `system/etc/gui/zv90x_gui_disp.json`
  (SHA-256 prefix `90225a2d2041`), `system/etc/media_storage_conf.json`
  (`3ab66119c070`), and `system/bin/setup_usb.sh` (`b754cbd9263c`, standard
  `rndis,mass_storage,bulk,acm[,adb]` compositions). The UVC debug path is
  present in every build (`init.e3t.usb.rc` `uvc.usb0`, `/data/enable_uvc`
  check in `start_dji_system.sh`, `test_usb_property.sh` with `uvc,bulk,adb` or
  `uvc,adb`); `init.e3t.usb.rc` changes only at `01.11.0000`
  (`ea597d164808` for `01.11`–`01.15`), `test_usb_property.sh` at `01.03`
  (`cce112e78b19` for `01.03`–`01.15`), and `start_dji_system.sh` settles at
  `01.07` (`e5d182b1c0b9` for `01.07`–`01.15`).
- **SELinux policy groups** (`sha256[:12]`):

| Policy file | Groups (builds) |
|---|---|
| `vendor/etc/selinux/precompiled_sepolicy` | `8e3a512c3778` (`01.01`); `b591cad9b9ac` (`01.02`); `99ff504b845b` (`01.03`–`01.04`); `90eed4550423` (`01.05`, `01.07`–`01.10`); `4cfdc8017e5a` (`01.06`); `955e6f141d75` (`01.11`–`01.15`) |
| `vendor/etc/selinux/vendor_sepolicy.cil` | `27fbc9594960` (`01.01`); `427534ee0a2c` (`01.02`); `ed20d6888de2` (`01.03`–`01.04`); `2a13aac29ba4` (`01.05`); `119b586aec24` (`01.06`); `1e1f8d7364de` (`01.07`–`01.10`); `0cab20a57f42` (`01.11`–`01.15`) |
| `system/etc/selinux/plat_sepolicy.cil` | `e6ea7c33bf56` (`01.01`–`01.05`); `19373f466171` (`01.06`–`01.15`) |
| Pigeon `sepolicy` | `35fc01756af3` (`01.01`); `efca5fec8a37` (`01.02`, `01.11`–`01.12`); `8169c6c507a6` (`01.03`, `01.08`, `01.15`); `db5e16a542c9` (`01.04`, `01.14`); `f02a20819a09` (`01.05`); `d00ed17a7c66` (`01.06`–`01.07`); `71bfd91bb434` (`01.09`); `4031caef87cf` (`01.10`); `6717edd8fbca` (`01.13`) |

- **Pigeon modem variant directories** (`vendor/modem_firmware/pigeon*`) change
  by build family: `01.01`–`01.02` carry `universal`, `wm162`, `wm169`,
  `wm169_unit`, `wm170`, `wm260`; `01.03`–`01.04` add `wm150_unit`; `01.05` and
  `01.07` add `wa233`/`wa520`/`wm2605`/`wm261`; `01.06` omits `wa233`/`wa520`
  (distinct `10.05.00.78` branch); `01.08` adds `wa140`; `01.11`–`01.15` add
  `za530`/`za530_lite`. No G2 build carries a `wm1695` (O3 Air Unit) variant
  directory.
- **AP/Pigeon binaries change every build:** `dji_glasses`, `dji_sys`,
  `dji_sdrs_agent`, `libapp_util.so` and `libwlm.so` have distinct hashes across
  the families (`libwlm.so` identical within `01.03`–`01.10` and within
  `01.11`–`01.15`; other UI/agent binaries differ per release). Build-gated
  hooks/addresses must be revalidated per build; static data is available for
  all 15, but runtime verification remains limited to `01.10`/`01.12`.

**Static questions closed:** 15-build identity table, package/plaintext/kernel
inventory, missing-artifact locations, identical display/media/USB gadget
configs, SELinux policy grouping, Pigeon variant/config transitions and key
binary churn. **Remaining hardware/external dependencies:** runtime root
ADB/SELinux/boot-hook/UI/Pigeon behavior on the 13 non-reference builds; G2
media clip/container/destination and recording/playback; Pigeon runtime
frequency change (LK reload; X164 caches channel in TCM) and stock
`libOmxMdcSenderSink` liveview injection; Pigeon DSP `X164/X450/X451` Ghidra
support (X2); G2 `01.15` and 13-build validation require a rooted G2 bench unit
or external reports. The bench G2 is currently stock `01.12` with root ADB
absent ([ZV900 recon](../root-and-security/zv900-goggles2-recon.md)); do not
flash or update over a rooted unit.

## 2. O4 Air Unit / Pro and SDR Transmission 2 (`DT501`)

### 2.1 Local artifact availability

**STATIC** inventory of the local archives:

- **O4 Air Unit (Lite, `e3t_za530`, build `29696`)**: sealed package
  `01.00.0400` (`ZA530_E3T`, module `0802`, `UFIE`/`PRAK` container) and cfg
  are present locally; no decrypted AP plaintext tree for this package was
  found in the inspected local plaintext locations. The extensive Lite facts in
  [O4 Air Unit hardware](../o4/o4-air-unit-hardware.md) remain the prior
  **LIVE** baseline.
- **O4 Air Unit Pro (`za530_pro` / `za5305`)**: no local AP package, cfg or
  plaintext tree was found. The local `za530_pro` directories in G3/N3 firmware
  and the local radio archive are **Sparrow2 radio/modem variants**, not an O4
  Pro AP image. The Pro radio-side static facts (CP2 capability `0xbc01`/`0x1bc01`,
  radio parity) are in [O4 TDD](../o4/o4-tdd-and-baseband.md) and
  [G3 1600 radio](zv902-1600-radio.md).
- **SDR Transmission 2 (`DT501` RX, `eagle4_dt501`, build `35728`)**: no local
  package or plaintext tree was found in the inspected archive locations; the
  prior **LIVE** RX baseline is [SDR 2 DT501 hardware](../o4/sdr2-dt501-hardware.md).
  No local `dt501_tx` package/plaintext or TX unit exists.

### 2.2 External local-reference evidence for O3 Air Unit and O4 Pro

The local `opendji-archive/reference/repos/dji-goggles3-display-unit` kit contains
external hardware notes not previously folded into the O4 pages. Treat these as
**EXTERNAL** (prior research on owned units), not OpenDJI live verification:

- **O4 Pro USB/update identity** (`AIR_UNIT_FIRMWARE_UPDATE.md`, measured Nov
  2026 on retail Pro/Lite units): Pro `iProduct` = `O4 Pro-<serial>` (Lite
  `O4-<serial>`), same VID:PID `2ca3:0020`, same configuration string
  `rndis,mass_storage,bulk,acm`, same MI_00/02/03–07 layout and interface-4
  DUML pipe (`0x04`/`0x85`); engine names `za530` (Lite) and `za5305` (Pro);
  Pro module `0802` = `ZA5305_E3T`, versions `10.00.16.20` (`01.00.0600`) and
  `10.00.17.06` (`01.00.0700`), package filenames
  `za5305_0802_v10.00.16.20_20260313.ar2.pro.fw.sig` and
  `za5305_0802_v10.00.17.06_20260623.ar2.pro.fw.sig`; Pro `antirollback="2"`
  while `01.00.0300` Lite has `antirollback="0"`; cfg.sig XML is readable,
  firmware payload is `IM*H`/`PRAK`/`UFIE` sealed and all published `UFIE` keys
  failed checksum in that archive. Assistant update flow, file-transfer phases
  and host map are documented there. OpenDJI has not reproduced `o4_identify.py`
  or root/recon on a Pro unit; Pro root/ADB, DUML destination/filter (`0x1D`
  hypothesis), SELinux address, partition table, modem pins, LK console and
  KEK table remain **hardware-gated**.
- **O3 Air Unit USB/DUML** (`AIR_UNIT_USB_PROBES.md`, Nov 2026 unactivated
  retail unit `WM1695 VT`, software `V01.02.0000`, module `0802`
  `WM1695_E3T` `50.00.51.50`): VID:PID `2ca3:0020`, shared serial, MI_00/01
  RNDIS, MI_02 mass storage, MI_03–07 vendor `ff/43/01`, command pipe interface
  4 (`0x04`/`0x85`), `bcdDevice 0x0409`; host map `00/01` answers at `0x1f`,
  `0x28`, `0xe0`, `0x48`, `0x68`, `0x88`, `0x89`, `0x0f`; file service at
  `0x1d00` (phases 06/08) and hazards are documented. This is useful external
  context for an O3 Air Unit bench unit, not an N3 pairing result.
- **Lite vs Pro distinction:** the Pro shares the same USB composition and
  vendor/interface numbering as the Lite in that kit, so `o4_identify.py`'s
  existing `iProduct` prefix `O4` matches both; disambiguate by `iProduct`
  (`O4 Pro-` vs `O4-`), engine name `za5305`/`za530`, or bus/address. All Pro
  live root/SELinux/modem steps remain unverified and must not reuse Lite
  addresses (`0x11c5999` is build `29696` only).

### 2.3 SDR 2 (`DT501`) remaining items

Retain the [SDR 2 hardware](../o4/sdr2-dt501-hardware.md) live RX scope:
DT501 **TX** live enumeration/DUML, UVC-mode reboot persistence and combined
DUML+ADB composition, pre-activation `19/31` `e8` behavior, O4 bench phases
0–7, `60/80/100 MHz` live negotiation, and TX/analog waveform evidence all
require owned hardware and separate RF/TX approval. Nothing in the local
archive adds a DT501 plaintext tree or TX artifact.

## 3. G3 `1400`/`1600` leftovers

- **G3 `1500` / build `35808`: absent offline.** Local archive inspection found
  no OTA package, `system`/`vendor` image or `kheaders.ko`; only the
  `ODJI-sd-builder` metadata profile (`g3-35808.json`, no firmware included) is
  recorded in [G3 storage/init offline](g3-storage-init-offline.md) §3.1.
  Static kernel/policy/profile verification remains **EXTERNAL-blocked** until
  a public package or a live `1500` unit dump is available.
- **G3 Pigeon relay static status:** G3 `1400` and `1600` `system/etc/dji.json`
  define Sparrow2 pins/bootctrl and `multi_type_compatibility` only; there is
  no `relay` configuration object and no Pigeon `ttyACM`/serial channel entry.
  `dji_sdrs_agent` still contains unlinked relay/ttyACM strings from the shared
  source (`sa_relay_*`, `find_ttyacm_name`, `/dev/pigeon_bringup_done`), and
  `dji_wlm` still switches on `0x510003` in its generic WMS message handler;
  neither proves a populated second module. The existing live check on G3
  reported no `ttyACM*` and no bring-up marker
  ([radio control and telemetry](../sdr/radio-control-and-telemetry.md) §5).
  **Remaining hardware/external:** a G3 board variant with a populated Pigeon
  module, or a live bus/sniffer + relay `try_open`/profile enumeration under an
  approved test (no relay spoofing, no firmware writes).
- **`duss-probe` G3:** static symbol/trampoline audit for `1400`/`1600` is
  complete and live injection succeeded with 515 events/25 s and `match=0`
  ([duss-probe README](../../mods/mods/duss-probe/README.md),
  [G3 1600 mods audit](../mods-and-ui/g3-1600-mods-audit.md) §2.3). The
  remaining capture requires a live **O4/WMS link** (hardware) so link-state
  events are emitted; G2 remains fail-closed pending a verified service-domain
  `dji_sys` preload path and live validation. No active write work is needed
  for the static audit.

## 4. O3 compatibility

**STATIC** comparison of local plaintext `system/etc/dji.json`
`sdrs_agent_service.configuration.multi_type_compatibility.multi_type_list`
and `vendor/modem_firmware/sparrow2` variant directories:

| Goggles build | `multi_type_default` | `support_type` names | `wm1695` variant dir |
|---|---|---|---|
| G2 all 15 (`01.01`–`01.15`) | `wm169` | `universal`, `wm150_unit`, `wm162`, `wm169`, `wm169_unit`, `wm170`, `wm260`, `wm2605`, `wm261`, plus `wa140`/`wa233`/`wa520` and `za530`/`za530_lite` on later builds | absent |
| G3 `01.00.0100`–`0200` | `wa520` | `wa520`, `wa233`, `wa140` | absent |
| G3 `01.00.0300` | `wa520` | adds `wm1695` | present (`wa234`, `wa521`, `wm1695`) |
| G3 `01.00.0900`–`1400` | `wa520` | `wa020`, `wa140`, `wa233`, `wa520`, `wa521`, `wa530`, `wm1695`, `za530_lite`, `za530_pro` | present |
| G3 `01.00.1600` | `wa520` | same 9 plus new `universal`/`wa030` radio dirs | present |
| N3 `0900`/`1000`/`1100`/`1300` | `wa521` | `wa020`, `wa520`, `wa521`, `wa530`, `za530_lite`, `za530_pro` | absent |

Static observations:

- `wm1695` (O3 Air Unit product code, per the local YStreamer product map and
  the O3 USB probe) first appears in G3 `01.00.0300` plaintext `dji.json` and
  `vendor/modem_firmware/sparrow2/wm1695/`; `0100`/`0200` lack it. This aligns
  with the dated G3 release-note version in
  [O3 and O4 compatibility](o3-compat-on-goggles.md). The local reference
  archive `dji-goggles-o3-compat` cached Assistant release JSON instead labels
  `01.00.0200` (2024-07-24) as O3 support and `01.00.0300` as Neo; the public
  release-note PDF and local plaintext table both point to `0300` for the
  compatibility-table/variant addition, so keep the discrepancy documented and
  prefer the dated release note plus plaintext evidence.
- N3 `0900`–`1300` plaintext trees (including `1300`) and their Sparrow2
  variant directories contain no `wm1695` entry, no `wm1695` variant folder and
  no `O3AU`/`ocusync` string in the inspected `system`+`vendor` scan. G3
  `1400`/`1600` do contain `wm1695` and expose it in the `dji.json` binding
  table. This closes the static config-level difference for N3 vs G3 O3; it
  does **not** prove hardware incompatibility or that adding the table/variant
  alone would work.
- G3 non-binding aircraft: G2's table includes `wm162` (Mini 3 Pro, O3) from
  `01.06` onward, while G3 `1400`/`1600` do not include `wm162` or `wa150`
  (Mini 5 Pro, O4+); N3 includes neither. This is a static allowlist/config
  absence consistent with a binding gate, not proof of the binding stage.
- Local reference repo `dji-goggles-o3-compat` argues G3 firmware is readable
  while N3's `2805` is `UFIE`-encrypted and contains no plaintext aircraft-name
  whitelist; `dji-n3-o3-research` reports no working N3–O3 firmware or
  demonstrated RF pairing. Our local on-device `dji_fw_verify` oracle has since
  produced N3 `1100`/`1300` plaintext for static study, but boot-chain keys,
  signature/anti-rollback and safe recovery remain blockers to any modified
  firmware; no O3-on-N3 test has succeeded or is claimed.

**Remaining hardware/external:** an owned N3 + O3 Air Unit pairing/video/control
test at recorded builds (plus G3 + O3 control), G3 + Mini 3 Pro / Mini 5 Pro /
Lito binding-stage logs, Avata 360 O4+ radio/PHY comparison, and external
reports if hardware is unavailable. No pairing-identity spoofing or firmware
updates are part of this plan.

## 5. Controllers (RC-N3, RC Motion 3, others)

**STATIC/EXTERNAL** local archive inventory:

- `opendji-archive/reference/repos/dji-rc2-research` covers **DJI RC 2**
  (`rc331`, `2ca3:1021`, vendor bulk IF0 + MTP IF1 + ADB IF2 offline), not
  RC-N3 or Motion 3. The existing guide table remains valid for RC 2 and
  RM-series.
- `opendji-archive/reference/repos/YStreamer` contains a product-code map with
  `RC151` = RC-N2, `RC151B` / `RC151B-WA150` = **RC-N3**, `RC221` = **RC Motion
  3**, `RC331` = DJI RC 2, and `ZA530`/`ZA5305` = O4 Lite/Pro. A recorded
  RC-N3 version reply at DUML address `0x0e` (`00 00 "rc151b rc ver.a" ...`)
  is in `devices.test.rs`; `WM1695` = O3 Air Unit. YStreamer documents RC-N2/N3
  on the remote's USB-C phone port: the remote resets the bus unless the peer
  presents an Android-accessory-style vendor interface (their gadget uses
  `18d1:2d00`/`ff/ff` with a bulk pair), sends H.265 live view, and supports
  keyframe request (`0x01/0x01` to remote `0x0e` with payload `24`); camera
  settings/battery are untested there. This is **EXTERNAL** experimental
  evidence, not an OpenDJI USB/root capture.
- **RC Motion 3**: only the product code `RC221` is in the local reference map;
  no USB descriptor, interface/endpoint capture, DUML traffic or firmware
  artifact exists locally. It has never been USB-present in OpenDJI runs.
- No local firmware artifact or plaintext tree for RC-N3/Motion 3 was found;
  G3 logs only show their radio-side MB host `0x60`/`0x65` polling when powered
  ([G3 MB route map](../protocol/g3-mb-route-map.md)). Root/ADB/DUML/identity
  of the controllers themselves remain unknown.

**Exact hardware bench requirements:** owned RC-N3 and RC Motion 3 with a
matching aircraft/radio; for the USB side, a Linux device-mode/OTG board
presenting an AOA-style vendor gadget (YStreamer's descriptor is a reference
starting point) or a USB analyzer between controller and host, because a
host-to-host PC connection is not the controller's phone-port topology; capture
descriptors, VID:PID, interface/endpoint classes, `iProduct`/`iSerial` (hash
serials), attach/reset behaviour, DUML version/identity and raw idle/motion
streams; separately capture controller↔G3/O4 pairing logs with `rc_watch.sh`
and blackbox `system.log`/`upgrade.log` events. Keep pairing spoofing and RF TX
behind separate approval; do not assume the RC 2 profile.

## 6. Offline completion boundary

| Track | 100% offline-complete now | Requires hardware or external source |
|---|---|---|
| G2 / ZV900 | 15-package/manifest/identity/kernel/config/policy/variant matrix; static plaintext+Ghidra coverage; artifact gaps located | Runtime on 13 builds; bench G2 root/recovery; media clip/destination; Pigeon runtime/LK and liveview injection; Pigeon DSP Ghidra support (X2) |
| O4 / SDR 2 | Local artifact availability; O4 Lite prior live baseline linked; Pro USB/update/radio static facts from local reference archive; SDR 2 artifact gap identified | O4 Pro live identity/root/SELinux/modem/backup/RF; SDR 2 TX, UVC persistence, combined DUML+ADB, O4 phases 0–7 and bandwidth negotiation |
| G3 leftovers | `1500` absent re-verified; Pigeon relay absence in G3 1400/1600 configs; duss-probe static/live-injection status; O3 `wm1695` table/variant timeline | G3 `1500` package/live dump; populated Pigeon board/bus test; duss-probe capture with live O4/WMS link; G2 service-domain preload path |
| O3 / controllers | Static `multi_type_list`/variant comparison across G2 15/G3 8/N3 4 builds; O3 Air Unit USB/DUML external evidence; RC-N3/RC221 product map and AOA topology evidence | Owned N3/G3 + O3/Mini 3 Pro/Mini 5 Pro/Lito pairing tests; RC-N3/Motion 3 USB descriptor/DUML capture + pairing logs; Avata 360 O4+ PHY |

No device, USB, RF or optical hardware was accessed and no shared global logs
were edited by this static audit.
