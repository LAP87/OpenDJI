# O4 Air Unit / Air Unit Pro — offline inventory and first-bench readiness plan

**Track T12 · 2026-12-19 · research/n3-unexplored @ `08baaed` · STATUS: PLAN + STATIC ONLY.**

Nothing in this document was executed against air-unit hardware: no power was applied, no
USB was opened, no DUML frame was sent, no root/flash/erase was attempted, and no `lsusb` or
descriptor query was needed on the Pi for this pass. Evidence labels follow
[`findings/README.md`](../README.md#reading-the-evidence): **STATIC** = local file/code
analysis, **EXTERNAL** = archived third-party report/capture, **HYPOTHESIS** = untested
inference. **LIVE** would mean measurement on our own air unit, and there is none yet.

This document deliberately separates facts verified from local bytes from the public
claims that the existing [`o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md) is built on.

---

## 1. Targets, names, and identifiers

| SKU | Retail module / fw | FCC ID / model | Air-side module (`0802`) | Goggles product def | Modem personality |
|---|---|---|---|---|---|
| DJI O4 Air Unit | `za530`, fw `01.00.0100`–`01.00.0400` | `SS3-DF3L290424` / `DF3L2904` | `ZA530_E3T`, module `0802`, `10.00.17.07` on 0400 | `products.json`: product_code `140`, `name: za530`, `type: unit`, `sdr_type: 113`, features `auto_lowpower`, `no_sdr_2.4G` | `za530_lite` → `drone_type 113`, `sdr_id 48641 / 0xbe01` |
| DJI O4 Wide Air Unit | shares O4 `za530` fw `01.00.0400` per release notes | filing not separately checked here | believed same `ZA530_E3T` / `0802`; **confirm from unit identity XML** | same `za530` entry | same `za530_lite` profile |
| DJI O4 Air Unit Pro | `za5305`, fw `01.00.0100`–`01.00.0700` | `SS3-DF3P290424` / `DF3P2904` | `ZA5305_E3T`, module `0802`, `10.00.16.20` / `10.00.17.06` (public) | `products.json`: product_code `141`, `name: za5305`, `type: unit`, `sdr_type: 114`, same features | `za530_pro` → `drone_type 114`, `sdr_id 48129 / 0xbc01` |

Evidence:
- **STATIC** local package XML and `IM*H` header: `opendji-archive/artifacts/fw-0400za530/za530.cfg.sig`
  and `za530_0802_v10.00.17.07_20260414.ar1.pro.fw.sig` (same bytes as the tar members in
  `firmware-archive/V01.00.0400_za530_dji_system.bin`). Device `za530`, formal `01.00.0400`,
  module id `0802`, version `10.00.17.07`, name `ZA530_E3T`, updater
  `op_lib_name="libeagle_md_up.so"`, `com_method="V1"`, `com_prama1="0x0801"`,
  `is_upgrade_center="true"`, `loader_needed="true"`, `support_multi_hw="false"`,
  `md5="b6a938e5360b0599c6d55a6f9bb1a01a"`,
  `md5_unsign="1fd76a35c490ab4df6141060d72d73fb"`.
- **STATIC** `firmware-archive/MANIFEST.json` records `V01.00.0400_za530_dji_system.bin` as
  `product: "za530 (O4 Air Unit)"`, 166,737,920 B, sha256 `6cc443dc…`, `verified: true`.
  (`opendji-archive/tools/rev/publish_index.py` mislabels `fw-0400za530` as “Goggles N3
  (ZV300) 01.00.0400 (za530)”; the tar XML is unambiguous O4.)
- **STATIC** `artifacts/g3-1400/dji.json` lines 2543–2554 and `artifacts/sdr-research/dji.json`
  lines 2491–2501: `multi_type_compatibility` lists `za530_lite` (`drone_type 113`,
  `sdr_id 48641`) and `za530_pro` (`drone_type 114`, `sdr_id 48129`), with
  `pair_auto_switch: 0`. `artifacts/fw-1000/root/etc/products.json` lines 174–205 carry the
  product-code/name/sdr_type/features entries.
- **EXTERNAL** `artifacts/rev-scratch/dji_res/gg_AIR_UNIT_FIRMWARE_UPDATE.md` §1–§3, §8
  (USBPcap captures of Assistant 2 updates on owned O4 Lite and Pro units) gives the same
  `za530`/`za5305` engine names, Lite `ZA530 AC Ver.01`, Pro `ZA5305 AC Ver.0`/`Ver.A`, and
  Pro module `ZA5305_E3T`.
- **EXTERNAL** `artifacts/rev-scratch/dji_res/rn.txt` (DJI O4 Air Unit Series release notes,
  2026-07-02) lists Lite/Wide `01.00.0400` (2026-06-25) and Pro `01.00.07.00` (2026-07-02),
  with earlier versions as summarised in §3.2 below.
- **HYPOTHESIS**: `za530_lite` / `za530_pro` are the **goggles-side** Sparrow2 modem
  personality folders selected when paired with the corresponding air unit; they are not
  the air unit’s own rootfs. Their names, `dji.json` mapping and `pigeon_current_type`
  (`artifacts/sdr-research/cali/nvram/pigeon_current_type` = `za530_lite`) align with the O4
  air-unit SKUs. The air unit’s own files must be read from the unit before treating the
  profile bytes as air-side firmware.

---

## 2. Artifact inventory (all local/offline)

### 2.1 O4 firmware packages and archive notes

| Path | Size | SHA-256 / notes |
|---|---:|---|
| `opendji-archive/artifacts/firmware-archive/V01.00.0400_za530_dji_system.bin` | 166,737,920 | `6cc443dc683743cc…`; plain tar with two members: `za530.cfg.sig` 2,080 B (`8d6bea70…`) and `za530_0802_v10.00.17.07_20260414.ar1.pro.fw.sig` 166,730,816 B (`878ae660…`, md5 `b6a938e5…`). |
| `opendji-archive/artifacts/fw-0400za530/za530.cfg.sig` | 2,080 | Identical to tar member; plain XML `<device id="za530">`, formal `01.00.0400`, `antirollback="1"`, `antirollback_ext="cn:1"`, `enforce="0"`, `enforce_ext="cn:0"`. |
| `opendji-archive/artifacts/fw-0400za530/za530_0802_v10.00.17.07_20260414.ar1.pro.fw.sig` | 166,730,816 | Identical to tar member. IM*H v2: header 224 B, RSA sig 384 B, payload 166,730,208 B; 1 chunk `0802` offset 0 size 166,730,187 at addr 0; `auth_alg=0x40003`, `auth_key=PRAK`, `enc_key=UFIE`, `anti_version=1`, `type=E3T`, version `0x0a001107`=`10.00.17.07`, date `0x20260507`=2026-05-07, `encr_cksum=0xaa432bdc`, `plain_cksum=1696827684`, `payload_digest=58d8173b…`. |
| `opendji-archive/artifacts/fw-0400za530/za530_0802_v10.00.17.07_20260414.ar1.pro.fw_0802.bin` | 166,730,187 | **Not verified plaintext.** md5 `5cddd936…`, entropy ≈7.999999 bit/B, no `IM*H`/ELF/zip magic; differs from the `.sig` payload at offset 608 (`5e1b130f…`, md5 `532a7502…`). Likely output of a failed `dji_imah_fwsig.py` decrypt with a wrong `UFIE` key (the generated `fw_head.ini` has a different `scramble_key` and a placeholder-looking `version=198.51.100.07`); do not use as firmware plaintext. |
| `opendji-archive/artifacts/fw-0400za530/ota/` | empty | No extra package payload. |

No local package exists for O4 Pro (`za5305`) or for Lite `0100`–`0300`; those are known only
from the archived public measurements (`air-unit-root-report.md` §2, `gg_AIR_UNIT_FIRMWARE_UPDATE.md` §8):

- `za5305_0802_v10.00.16.20_20260313.ar2.pro.fw.sig` — 167,880,288 B, md5 `eed2de81…` (Pro 01.00.0600, antirollback 2).
- `za5305_0802_v10.00.17.06_20260623.ar2.pro.fw.sig` — 167,404,352 B, md5 `3e6d950e…` (Pro 01.00.0700).
- `za530_0802_v10.00.14.45_20250528.ar0.pro.fw.sig` — 166,414,144 B, md5 `87a8a1bd…` (Lite 01.00.0300, cfg antirollback 0).

### 2.2 Modem/radio images and plaintext available now

| Path | Size | Notes / hashes |
|---|---:|---|
| `/tmp/zv900/airunit/lite_l1c.img` | 620,640 | sha256 `176dc86e…`; identical to `sdr-research/sparrow2-fw/za530_lite/l1c.img`. IM*H v2 PRAK/TBIE, 2 chunks: BLLK 322,636 @ `0x71000000` + L1C2 297,332 @ `0x73018000`; `plain_cksum=0x1a184dee` (437,800,430). |
| `/tmp/zv900/airunit/pro_dsp.img` | 245,408 | sha256 `fa5afb25…`; identical to `sdr-research/sparrow2-fw/za530_pro/dsp.img`. IM*H v2 PRAK/TBIE TBLD, BLLK 244,800 @ `0x73200000`, `plain_cksum=0xeb6d6605`. |
| `sdr-research/sparrow2-fw/za530_lite/{ap,cp,dsp,l1c}.img` | 330,848 / 441,440 / 245,408 / 620,640 | sha256 prefixes `d42f003b`, `ff5debfb`, `bcf07066`, `176dc86e`. |
| `sdr-research/sparrow2-fw/za530_pro/{ap,cp,dsp,l1c}.img` | 330,848 / 441,440 / 245,408 / 620,640 | sha256 prefixes `54fafebc`, `34fdab5c`, `fa5afb25`, `00767e41`. |
| `sdr-research/cali/nvram/{pigeon_current_type,nvram_za530_lite,nvram_za530_pro}` | 10 / 1,120 / 1,120 | `pigeon_current_type` contains `za530_lite` (no newline). `cp_nvram.bin` hashes differ (`e62fe1a6…` vs `4d48796c…`). |
| `artifacts/sparrow2-plaintext/dsp_bllk.bin` | 244,800 | sha256 `b1b0892e…`, md5 `75dd4a01…`, word sum `0xeb6d6606` = `za530_lite/dsp.img` `plain_cksum`. Plaintext `za530_lite` DSP. |
| `artifacts/sparrow2-plaintext/l1c_bllk.bin` + `l1c_seg1.bin` | 322,636 + 297,332 | md5 `2f5b169dbbf84897a6404b5408d639ff` / `5e064c895236a2e79f95c2d2af20f20e`. Padded word sum of both chunks = `0x1a184dee` = `za530_lite/l1c.img` `plain_cksum`. **N3/za530_lite L1C and L1C2 plaintext is therefore already in the lab archive** (see §3.5). |
| `/tmp/zv900/pigeon-cp/out/` | X450 827,584; X451 477,344; RTOS 3,633,668; X164 995,808; M0IM 6,112; PHYS 8,192; RFNV 65,536; SHRI 56 | Decrypted G2 Pigeon `cp.img` chunks; hashes e.g. X450 `d032e6cc…`, X451 `2af384be…`, RTOS `e2d7f538…`; container `cp.img` is TKRN/PRAK/TBIE/auth_alg 2, 8 chunks. |
| `/tmp/zv900/pigeon-stock/out` + `nout` | 6,015,040 cp; 25,368,768 normal; 544 info; extracted rootfs | Plaintext G2 `cp.img`/`info.img`/`normal.img` and `normal_LRFS.rootfs` (init, USB config, adbd, etc.). |
| `~/.opendji-safe/zv900/pigeon_variants/pigeon_za530/` | X450 928,704; X451 482,272; RTOS 3,819,304; X164 1,007,584 | A second Pigeon variant available for differential RE; provenance not re-derived here. |
| `artifacts/zv300-0900/root_vendor/modem_firmware/sparrow2/za530_*`, `artifacts/g3-1400/root_vendor/...` | — | Goggles root filesystem copies; useful for `dji.json`, `products.json`, `pigeon_current_type` and profile inventory, not air-unit rootfs. |

### 2.3 Host-side code, decompilation, and docs

- `tools/duml/exp_blackbox_rce.py`, `tools/duml/duml/{frame,client,transport,payload,cli}.py`,
  `tools/duml/README.md`; `tools/pigeon/pigeon_unpack.py` (Pigeon container parser/decryptor).
- `artifacts/decomp-matrix/{zv300-0900,fw-1000,dji_blackbox}` and
  `g3-full/fw-1400zv902/dji_blackbox/decomp.c`; `zv300-0900/decomp/{dji_blackbox.c,
  libduml_frwk.so.c, dji_sdrs_agent.c}`; `g3-1400/bin` and `lib64`.
- Local findings: [`o4-airunit-attack-plan.md`](o4-airunit-attack-plan.md),
  [`../o4/pigeon-o4-phy.md`](../o4/pigeon-o4-phy.md),
  [`../o4/o4-link-phy.md`](../o4/o4-link-phy.md),
  [`../o4/o4-gyro-telemetry.md`](../o4/o4-gyro-telemetry.md),
  [`../sdr/sparrow2-firmware-map.md`](../sdr/sparrow2-firmware-map.md),
  [`../sdr/sparrow2-dsp-vs-pigeon-ceva.md`](../sdr/sparrow2-dsp-vs-pigeon-ceva.md),
  [`../sdr/rxdfe-and-iq-streaming.md`](../sdr/rxdfe-and-iq-streaming.md),
  [`n3-root-and-persistence.md`](n3-root-and-persistence.md),
  [`ap-entry-surfaces.md`](ap-entry-surfaces.md),
  [`n3-explore-tx-emissions.md`](n3-explore-tx-emissions.md).
- Archived public docs: `artifacts/rev-scratch/dji_res/{air-unit-root-report.md,
  gg_AIR_UNIT_FIRMWARE_UPDATE.md, gg_AIR_UNIT_USB_PROBES.md, o4root_README.md, o4_spawn_o4.py,
  o4_root_and_adb.py, o4_usb_adb.sh, o4_specs.txt, o4_faq.txt, um.pdf/um.txt, rn.pdf/rn.txt}`,
  plus `artifacts/rev-scratch/fcc/*` and `reference/repos/dji-goggles3-display-unit/AGENTS.md`.
- Also checked `~/goggles-backup/n3-oracles-20261219/trackB-ta-layouts.md`; it has no
  O4/za530-specific entries.

---

## 3. Known facts vs unknowns

### 3.1 Firmware containers, anti-rollback, and extraction status

**STATIC** on the local 0400 Lite package:
- `IM*H` v2, 224 B header (1 chunk header at 192), 384 B RSA-3072 signature (`auth_alg
  0x40003`, `PRAK`), 1 encrypted chunk `0802`, `enc_key=UFIE`, no compression, type `E3T`,
  `anti_version=1`. The XML release has `antirollback="1"`, `enforce="0"`, valid
  2026-05-07 → 2027-05-07. This confirms the public claim that Lite `01.00.0400` raises
  anti-rollback to 1.
- Payload is high-entropy and has no magic; public `PRAK-2021-09` fails the Pro signature
  and all six public `UFIE` keys fail the plaintext checksum on both Lite and Pro
  (**EXTERNAL** `air-unit-root-report.md` §2, `gg_AIR_UNIT_FIRMWARE_UPDATE.md` §8). No
  offline extractor for the `0802`/`E3T` payload is available.
- The `fw-0400za530/fw_0802.bin` tree is a **failed extraction artifact**, not plaintext:
  its bytes differ from the `.sig` payload and it has ~8.0 bit/B entropy. Treat the
  `PRAK`/`UFIE` payload as unavailable until a live extraction or a new key/oracle exists.
- Container classes are distinct: O4 air-side `0802` is `IM*H`/`E3T`/`PRAK`/`UFIE` (1 chunk,
  RSA-3072); Sparrow2 radio blobs are `IM*H`/`TBLD`/`PRAK`/`TBIE` (or TKRN/TBIE for G2
  Pigeon); G2 Pigeon uses RSA-2048/`auth_alg 2` 8-chunk containers.

### 3.2 Firmware version lineage (EXTERNAL docs; local bytes only for 0400)

| Date | O4 Air Unit / O4 Wide | O4 Air Unit Pro | Module file / version notes |
|---|---|---|---|
| 2025-01-09 | 01.00.01.00 | 01.00.01.00 | first public release notes |
| 2025-03-06 | 01.00.02.00 | 01.00.02.00 | |
| 2025-06-11 | 01.00.03.00 | 01.00.03.00 | Lite 03.00 cfg `antirollback="0"`, module `za530_0802_v10.00.14.45_20250528.ar0...` (EXTERNAL) |
| 2026-01-19 | — | 01.00.04.00 | |
| 2026-03-05 | — | 01.00.05.00 | |
| 2026-03-25 | — | 01.00.06.00 | Pro `10.00.16.20`, `..._20260313.ar2...`, antirollback 2 (EXTERNAL) |
| 2026-06-25 | 01.00.0400 | — | local package `10.00.17.07`, file date 20260414, XML date 2026-05-07, antirollback 1 (STATIC) |
| 2026-07-02 | — | 01.00.07.00 | Pro `10.00.17.06`, `..._20260623.ar2...` (EXTERNAL) |

Wide Air Unit is named alongside Lite in the 0400 release notes and manual; no separate
module or package has been verified locally. Confirm SKU via the unit’s identity XML and
physical/manual markings before choosing a power profile.

### 3.3 USB composition (EXTERNAL capture; no live air unit here)

From `gg_AIR_UNIT_FIRMWARE_UPDATE.md` §1 (O4 Lite and Pro) and `air-unit-root-report.md` §1,
cross-checked with O3 `gg_AIR_UNIT_USB_PROBES.md` §1:
- `2CA3:0020`, `bcdDevice 0x0504`, gadget serial shared `123456789ABCDEF`, strings `DJI` /
  `BULK Interface`, config string `rndis,mass_storage,bulk,acm`.
- Interfaces: `MI_00` RNDIS, `MI_02` mass storage, `MI_03`–`MI_07` vendor `ff/43/01` with
  bulk pairs `0x03/0x84` … `0x07/0x88` (512-byte packets). **DUML only on interface 4**
  (`0x04` OUT / `0x85` IN).
- **No ADB or ACM interface** despite the config string naming `acm`; stock composition has
  neither. O3 differs in `bcdDevice 0x0409`, LUN0 `InternalStorage` 20.7 GiB exFAT, RNDIS
  `192.168.42.1/24` host / `192.168.42.2` unit, TCP 21 and 8901–8904 open; activated O4 Pro
  reportedly had no open port (EXTERNAL single observation; do not generalise).
- O4 Lite/Pro are indistinguishable on the bus except Windows `BusReportedDeviceDesc`
  `O4-<serial>` vs `O4 Pro-<serial>`; Linux `iSerial` is the shared dummy string.
- `air-unit-root-report.md` §1 notes Linux USB autosuspend instability on O4 `01.00.0200`
  (anecdote) and public root scripts disable autosuspend for `2ca3`.
- O3 vendor control requests (`0x41`, `0x42` on interface 4 / EP `0x04`, `0xC1` IN) killed
  the USB port unpredictably (recovery 48 s to 93 min, sometimes self-recovered, sometimes
  needed replug; `gg_AIR_UNIT_USB_PROBES.md` §7). **Never send vendor control requests.**

### 3.4 Host IDs, DUML routing, and address math

Frame facts (**STATIC** [`tools/duml/duml/frame.py`](../../tools/duml/duml/frame.py),
**EXTERNAL** `gg_AIR_UNIT_FIRMWARE_UPDATE.md` §2):
- V1 frame: `55 | len_lo | len_hi(ver=1 in bits 2..7) | crc8 | sender | receiver | seq u16
  LE | type | cmd_set | cmd_id | payload | crc16 LE`. CRC8 seed `0x77`, reflected poly
  `0x8c`; CRC16 seed `0x3692`, reflected poly `0x8408`. `type` is one byte: `0x40` request
  with ack, `0xC0` reply, `0x00` push; max payload 1011 B.
- Host id is a 16-bit pair `(type << 8) | number`; the one-byte wire address is
  `((number & 7) << 5) | (type & 0x1f)`. The public write-up’s note that `48` is `0x0802`
  matches this formula.

| 16-bit host | wire byte | Role / evidence |
|---|---:|---|
| `0x0a01` | `0x2A` | PC/Assistant (capture sender `2a 48 ...`) |
| `0x0a00` | `0x0A` | PC/root-script sender in public O4 `o4_spawn_o4.py` and `exp_blackbox_rce.py` default `--src` |
| `0x0801` | `0x28` | O4 capture: set time (`cmd 0x4a`), status pushes; O3 `0x28`/`0xe0` re-route to `08:01` |
| `0x0802` | `0x48` | O4 **upgrade centre** / module `0802`; starts heartbeat; `get_version` returns `ZA530 AC Ver.01` / `ZA5305 AC Ver.0` + module version (bytes reversed: `14 10 00 0a` = 10.00.16.20) |
| `0x0803` | `0x68` | O4 capture: serial number, `cmd 0x51 [04]` → 16 chars; O3 `0x68` → `08:03` |
| `0x0804` | `0x88` | O4 capture: accepts empty `cmd 0x0e` once/sec; O3 `0x88` → `08:04` |
| `0x0904` | `0x89` | O3 answered `09:04`; mostly unanswered on O4 |
| `0x0f00` | `0x0F` | O3 31-byte record; O4 not in main host table |
| `0x1f00` | `0x1F` | O4 version host (`ZA530 AC Ver.A` / `ZA5305 AC Ver.A`) |
| `0x1d00` | `0x1D` | O3 blackbox **file service** `1d:00`; **public O4 root claim** says `dji_blackbox` `19/31` answers at `0x1D` (single public repo claim, not statically verified on O4) |
| `0x1d02` | `0x5D` | Goggles-side `dji_blackbox` (`blackbox_local` table has `host: blackbox`, `index: 2`); the role index differs from `0x1d00` by 2, explaining `0x1D` air vs `0x5D` goggles |

**Goggles-side air routes** (STATIC `artifacts/g3-1400/dji.json`, compared with N3
`artifacts/sdr-research/dji.json`; these are the **goggles’** router tables, not the air
unit’s):
- `system_service/mb_route_table/system`:
  - `82` → `ve_air` index 2, `channel: bulk`, `protocol: v1` (G3) / `hp` (N3), `status: 0`,
    `bulk.dev=/bulk/e3t_sys-s2_hs`, interface 9, `ep_out 0x0a` / `ep_in 0x8a`,
    `route_control.auto_switch=1`, uevent `/sys/bus/usb/devices/2-1`.
  - `86` → `ve_air` index 6, `bulk`, `v1`, `status: 0`, `/bulk/s2`, interface 4,
    `ep_out 0x05` / `ep_in 0x85`.
  - `f2` → `s_to_p_air` index 2, `bulk`, `v1`/`hp`, `status: 0`, same `/bulk/e3t_sys-s2_hs`
    interface 9.
  - `e0`/`e1`/`e2` → `vt_gnd` indices 0/1/2, `bulk`, `v1`, `status: 0`, `/bulk/s2` iface 4.
- `lte_service/mb_route_table/lte` (host `vt_gnd` index 6):
  - `81` → `ve_air` index 1, `wl` (iwlan0, lte), `status: 1`;
  - `95` → `vt_air` index 5, `wl`, `status: 1`;
  - `97` → `vt_air` index 7, `wl`, `status: 1`; `service_module_id: "0x0e06"`.
- `system_service/configuration/sub_devices/eagle`:
  `gfsk_agent_host_id: {target: vt_gnd, index: 3}`, `with_gfsk_rtc: 1` (same in N3/G3 JSON).
- `blackbox_service/mb_route_table/blackbox_local`: `host: blackbox`, `index: 2` → packed
  `0x5D` on goggles. Air-side `0x1D` = `0x1d00` (index 0) is a different role slot; the
  O3 file service at `1d:00` and the public O4 `dji_blackbox` claim share the same 8-bit
  destination but the O4 service/role index has not been confirmed from an air-side
  `dji.json`.
- **Caveat**: `status: 0` on the `system_service` bulk routes and `hp` vs `v1` between N3
  and G3 mean the attack plan’s “air-side routes exist” statement is a route-table
  observation, not a live forwarding proof. No public write-up demonstrates DUML over RF
  from goggles to an O4 air unit; treat surface B as unverified.

### 3.5 `exp_blackbox_rce.py --dst 0x1D` audit (STATIC)

File: [`tools/duml/exp_blackbox_rce.py`](../../tools/duml/exp_blackbox_rce.py). Confirmed:
- `--dst` exists (default `0x5D`), parsed with `int(s, 0)`; `--src` default `0x0A`;
  `SRC_DEFAULT=0x0A`, `DST_DEFAULT=0x5D`, `CS=0x19`, `CID=0x31`.
- `build_payload(client_string)` emits exactly
  `01 02 00 <len> <client_string> 00`; `len` is one byte and strings >254 B are refused.
  `--cmd` additionally requires the string to start with `foo;` and be ≤254 B; `--raw`
  max 254 B. `--cancel`/`--stop` use `08`/`02 02 00 03 foo 00`.
- Requests use `cmd_type=0x40`, source `0x0A`, destination `--dst`; `DumlClient.send`
  builds the V1 frame and `DumlClient.drain` collects replies. Reply matching requires the
  swapped `(sender,receiver)`, same seq, and `(0x19,0x31)`.
- Safety gating: all transmitting modes require `--send --yes`. **However `--probe` without
  `--send --yes` still opens `UsbTransport.find()`**, which claims interface 4
  (`0x04/0x85`) and detaches any bound kernel driver, then sends nothing. There is no
  `--iface` option; discovery filters by interface 4, not PID.
- `probe_usb()` filters only VID `2ca3` and prints all DJI devices; it does not reject a
  goggle or other composite that happens to expose interface 4. On a shared bench, close
  other DJI tools and attach only the air unit.
- **Hint bug**: `--shell` prints `nc 192.168.60.2 4444` (goggles RNDIS subnet). Public O4
  root material uses RNDIS `192.168.42.2:4444`; the payload itself starts
  `/system/xbin/busybox nc -l -p 4444 -e /system/bin/sh`, but connect to the O4 address
  `192.168.42.2` (after the correct RNDIS address is configured on the host).
- **`--scan` is not a first-session action**: it sends 128 frames for `(0x19, 0x00..0x7f)`
  plus 255 frames for `(*, 0x31)` (383 frames), and O3’s ~27k-frame sweep left 24+
  tombstones/crash collections invisible to the host (`gg_AIR_UNIT_USB_PROBES.md` §6). Do
  not sweep on first contact.
- **Reply-code discrepancy to record**: public `o4root_README.md` says `0x00` = command ran
  with exit status 0; the current tool comment (2026-12-18, line 22–29) reports that `00`
  only means the handler accepted and ran `system()` and is **not** an exit-status echo
  (`foo;sh /data/dji/boot-adb.sh` returned `00` when the script was missing). `e8` = handler
  alive / `df|grep` found nothing (shell ran); `d7` = exporter busy; `e0` = no handler at
  that `(cs,cid)` (could be moved ID/build, not proof of absence).
- **Static-only limit**: the handler `19/31` is statically proven in N3 `dji_blackbox`
  (`bb_event_cb_log_export_ext` @ `0x0015ff80` in zv300-0900, `bb_exp_ext_log_export_start`
  @ `0x001604f0`; N3 live verified on fw 0900 in `n3-root-and-persistence.md` §1). N3
  `01.00.1000` added `bb_misc_path_char_whitelist_check` @ `0x001381f0` and rejects
  metacharacters/`..`; G3 1400 also contains a whitelist function. **No O4 `dji_blackbox`
  binary is available**, so whether O4 0100–0400 has the same unquoted `busybox df | grep
  %s` sink is a single public claim (`He-no3opbc9l/dji-o4-root`, tested on Lite
  0100–0400), not a static fact. The O4 `0400` package is newer than N3 `0900`, so a
  whitelist regression is a real risk to test at the bench gate.

### 3.6 Components, power, cable, and UART

**EXTERNAL** FCC internal-photo report (`air-unit-root-report.md` §1; archive photos under
`artifacts/rev-scratch/fcc/{img,nl,pro_img}`, `pro_internal.pdf` is an image-only/Cloudflare
HTML placeholder in one copy; `rev-scratch/fcc/img/cz_*.jpg`, `proboard.jpg`, `top3.jpg` are
local crops):
- Main SoC house-marked `E3TB`; radio die `S2BH / V20R01 2415 / P44W7.00` (S2 / “Sparrow 2”
  family); DRAM `CXMT CXDB3AAM`. The Pro board is reported to carry the same trio.
- No discrete eMMC/NAND/UFS visible on either side of either board; storage is PoP-stacked
  or under the shield, vendor/part unknown until teardown/photos.
- **EXTERNAL** FCC grants: O4 Air Unit `SS3-DF3L290424` (grant 2024-11-29, model `DF3L2904`)
  and Pro `SS3-DF3P290424` (grant 2024-12-06, model `DF3P2904`), both 15E only, 5.1 G
  `5157–5245 MHz` and 5.8 G `5730.5–5844.5 MHz`, no 2.4 GHz/no DFS, 10/20/40/60/80 MHz.
  Lite conducted output from grant table 0.042 W (5.1 G) / 0.469 W (5.8 G); Pro table up to
  0.92–0.995 W (5.8 G, MIMO note). Antenna datasheets: Lite `ZA530 lite SDR Ant` monopole
  1.5 dBi; Pro `ZA530 PRO antenna` dipole −0.5/+0.5 dBi (`ant_DF3L.txt`/`ant_DF3P.txt`).
  `products.json` carries `no_sdr_2.4G` for both `za530`/`za5305`.

**STATIC** manual `artifacts/rev-scratch/dji_res/um.pdf` / `um.txt` §§2–4:
- Power on the **3-in-1 cable**, not USB-C (`USB-C` is the setup/Assistant port, p.5):
  - O4 Air Unit and O4 Wide Air Unit: **3.7–13.2 V**; BEC ≥10 W (e.g. 5 V/2 A); 1S battery
    port must stay >3.7 V under load.
  - O4 Air Unit Pro: **7.4–26.4 V**; BEC ≥13.5 W (e.g. 9 V/1.5 A).
  - 3-in-1 six-wire pinout: VCC red (power), GND black (power GND), Receiver white
    `UART_RX` (to FC OSD TX, 0–3.3 V), Transmitter grey `UART_TX` (to FC OSD RX, 0–3.3 V),
    GND brown (signal GND), S.Bus yellow `DJI HDL` (to FC S.Bus, 0–3.3 V).
  - UART is MSP DisplayPort/OSD to a flight controller (`§4.6`, Betaflight MSP+Displayport,
    115200 baud); **it is not a shell/console and not documented as a recovery port**.
  - Do not connect the power cable directly to GND or plug/unplug cables while powered;
    metal shell gets hot; ventilation/heat-sinking is required.
  - Ground low-power mode: standby from cold start ~2.5 min (Lite/Wide) / ~20 min (Pro)
    at 25 °C; auto low-power on the ground prevents overheating, can stop recording and
    limit transmission; automatic over-temperature shutdown in standby; in flight
    over-temperature stops recording/reduces bitrate. An unactivated unit limits TX to
    ≤20 mW. Manual TX levels: 25/50/100/200/400/700/1200 mW (1200 Pro only; above 700 mW
    auto-adjusts toward 700 mW).
- Manual §4.4/§4.5: max manual bandwidth 40 MHz on Goggles 2/Integra; 60 MHz only with
  certain goggles such as Goggles 3 (product specs also list N3); channel centres 5794.5
  MHz (60/40), 5768.5/5789.5/5814.5 MHz (20/10). Racing mode 20/40 MHz.

### 3.7 O4 link PHY/modem: what is known and what is already static-analysable

Known (**STATIC** local plaintext / **EXTERNAL** PHY note):
- G2 Pigeon `cp.img` chunks (all present in `/tmp/zv900/pigeon-cp/out`):
  `X450` (`XC4500_0`, 827,584 B) carries sync/channel-estimation and the numerology table
  at `0x58030` (FFT 128…4096, scales 1…32, CP ladders); `X451` (`XC4500_1`, 477,344 B)
  carries MIMO demod; `RTOS` (3,633,668 B) contains `P_DIAG_HLC_ACCESS_MEMORY_REQ` (mode
  0 read / 1 write), `RRC_ACCESS_MEMORY_REQ`, Opus/video/display paths, `PHYS` 8,192 B,
  `RFNV` 65,536 B. Error vocabulary: PDSCH/BCH/RACH/RAR/PUCCH/SRS/RTK beacon. See
  [`../o4/pigeon-o4-phy.md`](../o4/pigeon-o4-phy.md) §§1–3.
- N3 Sparrow2 `dsp_bllk.bin` (244,800 B, sha `b1b0892e…`) has the matching cluster at
  `0x2f774` with FFT `64,128,256,512,1024,2048,4096,8192` and the same vocabulary
  (“pdsch sync type error”, “BCH Sync work best ant error”, “RTK BEACON SYNC STATUS ERR!”,
  “sync: do not support bw<=5Mhz”). Both are the same modem algorithm family; Pigeon
  X450/X451 and Sparrow2 DSP share CEVA X/XC-style headers/padding but code overlap is low
  (see [`../sdr/sparrow2-dsp-vs-pigeon-ceva.md`](../sdr/sparrow2-dsp-vs-pigeon-ceva.md)).
- `za530_lite` and `za530_pro` DSP images are IM*H/PRAK/TBIE `TBLD`, 1 BLLK chunk at
  `0x73200000`; Lite `plain_cksum 0xeb6d6606`, Pro `0xeb6d6605`; `za530_lite` plaintext
  matches `sparrow2-plaintext/dsp_bllk.bin`. `za530_pro` DSP/l1c and both l1c images are
  not decryptable with the six public TBIE keys (**STATIC** headers + **EXTERNAL** doc).
- **Correction to the older note in `pigeon-o4-phy.md` §7**: the N3 `za530_lite` L1C2
  plaintext is already available in `artifacts/sparrow2-plaintext/l1c_seg1.bin` (297,332 B,
  md5 `5e064c89…`) together with `l1c_bllk.bin` (322,636 B, md5 `2f5b169d…`); their padded
  word sum is exactly `za530_lite/l1c.img` `plain_cksum 0x1a184dee`. Only the `za530_pro`
  L1C2/l1c variant remains without an offline plaintext dump. The air unit’s own flash
  images still need a live read/dump.
- L1C `bw_code → samples/ms` raw words at `l1c_bllk.bin` `0x4769c` are
  `[3840, 3840, 3840, 7680, 15360, 30720, 61440, 122880]` (codes 0..7; code 7 =
  122.88 MSPS, the 80 MHz-class rate), with sentinel/second table entries nearby. Findings
  [`../sdr/rxdfe-and-iq-streaming.md`](../sdr/rxdfe-and-iq-streaming.md) lists the same
  ladder through code 7 (`122.88 MSPS`). The attack plan’s statement that the goggles’ L1C
  table “stops at bw_code 6 (61.44 MSPS = 40 MHz)” is **not supported by the plaintext
  bytes** and should be revisited. What remains unknown is which codes `CalFftSize`/the
  stock link accepts (strings: `Error: unknown bw type in CalFftSize`, `do not support
  bandwidth`), how 60 MHz vs 80 MHz is selected (L1C2 overlay vs UL CA vs `bw_cfg`), and
  whether the goggles N3/G3 actually negotiate 60 MHz on the air link.
- G2 Pigeon `PHYS`/`RFNV` decode and the XC4500 ISA/table mapping are unfinished; N3/G3
  `libduml`/`dji_sdrs_agent` can show how the selected modem profile/NVRAM is loaded and
  how air-unit identity reaches the router, but not the air unit’s own radio binary.

### 3.8 Gyro / telemetry, and other air-side unknowns

- **EXTERNAL only** ([`../o4/o4-gyro-telemetry.md`](../o4/o4-gyro-telemetry.md)): some O4
  recordings’ MP4 `djmd` track contains fused orientation quaternions `[w,x,y,z]`, with
  duplicated values and ~1,000 unique samples/s; abrupt orientation changes without
  matching motion were reported; a relation to sensor initialization is a hypothesis, not
  a proven defect. The manual only confirms a camera IMU (24–30 kHz resonance can affect
  RockSteady/EIS) and recording/EIS features. There is no local air-unit binary, gyro log,
  or MP4 sample in this archive; no inference about the air-side IMU/telemetry path is
  LIVE-verified. Static lead only: N3/G3 `decomp/libapp_util.so.c` contains the setting
  string `za530_head_track_switch` (parameter ID `0x38` in that table), showing the UI has
  an O4 head-tracking toggle, but not how air-side gyro data is transported.
- Air-unit unknowns today: partition table/storage layout, boot flags/verity/secure-debug/
  fuses, `dji.json`, running service set, `pigeon_current_type`/modem files, whether
  `dji_blackbox` at `0x1D` exists on Pro/0400 and whether the N3-style whitelist is present,
  root keys/certs, exact S2 modem firmware version/decryption key slot, and whether
  60/80 MHz and 2.4 GHz are RF-front-end limits or firmware masks (`no_sdr_2.4G` feature
  flag + FCC 5.1/5.8 filings vs L1C band table containing a 2.4 GHz row and 2.4 GHz
  antenna capability on goggles).

### 3.9 Static RE that can be done now, without hardware

1. **L1C2 / bandwidth code analysis on the N3 `za530_lite` plaintext** — disassemble
   `l1c_bllk.bin` (`0x71000000`) around `CalFftSize`/bandwidth validation and
   `l1c_seg1.bin` (`0x73018000`) around `0x73018bd8`/queue records; resolve the `0x4769c`
   code ladder, code-7 (122.88 MSPS) use, 60 vs 80 MHz selection, and compare expected
   air-side behavior with `za530_pro` container headers/hashes. This is the highest-value
   offline PHY task because `za530_lite` is the profile selected for the O4 Lite link.
2. **Pigeon XC4500 table/ISA work** — from `/tmp/zv900/pigeon-cp/out/cp_X450.bin`,
   `cp_X451.bin`, `cp_RTOS.bin`, `cp_PHYS.bin`, `cp_RFNV.bin` and the
   `pigeon_variants/pigeon_za530` variant; verify table decode at `0x58030`, map
   `CalFftSize`/bandwidth handling and `P_DIAG_HLC_ACCESS_MEMORY_REQ` / `RRC_ACCESS_MEMORY_REQ`
   protocol; compare Pigeon and Sparrow2 DSP tables/cluster (`0x58030` vs `0x2f774`).
3. **Host DUML/DUSS binaries** — `libduml_frwk.so` (G3 `artifacts/g3-1400/lib64`, N3
   `zv300-0900/decomp/libduml_frwk.so.c`, `fw-1000/decomp`), `dji_sdrs_agent` multi-type
   switching (`sa_switch_multi_firmware`, `sa_copy_fw_to_pigeon_default`,
   `pigeon_current_type`), and `dji_blackbox` parser/whitelist diffs (N3 0900 vs 1000 vs G3
   1400 `bb_misc_path_char_whitelist_check`). This can predict what O4 0400 likely does,
   find route-table/host-id constraints, and prepare a read-only identity parser.
4. **`libeagle_md_up.so` and `/data/upgrade` protocol** — inspect the updater library on the
   goggles roots and the `050`/`0802` upgrade metadata (`com_prama1=0x0801`) to map the
   air-side update host/protocol without touching the unit; useful only if the update
   chain is later considered as an alternative root surface.
5. **O4 package container utilities** — keep the `IM*H` header/chunk parser and all public
   PRAK/UFIE key attempts reproducible offline; do not mistake failed `dji_imah_fwsig.py`
   output for plaintext (see §2.1). If a new key/oracle or a second package (Pro) arrives,
   re-run digest/checksum verification before analysis.
6. **Gyro/telemetry lead** — inspect the G2 Pigeon `normal_LRFS.rootfs`/media stack and N3/G3
   `libapp_util`/`dji_wlm`/`dji_sdrs_agent` for telemetry/IMU metadata generation and the
   `za530_head_track_switch` path; without an O4 air-unit recording/binary this remains
   limited to UI/service-side prep.

Cannot be resolved offline: air-unit `0802` E3T payload contents, air-unit partition layout
and boot flags, air-unit `dji.json`/service map, exact `0x1D` handler/whitelist state, exact
air-side L1C2/DSP binary and key slot, and live RF/thermal/gyro behavior.

---

## 4. First bench session — readiness checklist and script plan

**PLAN ONLY. Do not execute this section from this track. No RF transmit, no flashing, no
writes to boot/partitions/`/system`/`/vendor`/`/dev/mem`, no root attempt until the gate is
explicitly approved.** Commands below are written for a future operator on a Linux host
with the unit in front of them; they were **not** run here.

### 4.1 Gate 0 — pre-power checklist

- [ ] Identify the exact SKU from the physical label/manual: O4 Air Unit / O4 Wide Air Unit
      (`3.7–13.2 V`) vs O4 Air Unit Pro (`7.4–26.4 V`). If uncertain, use a current-limited
      bench supply at **9 V** (inside both ranges) with ≥13.5 W capability and ~1.5–2 A
      limit; never use 17 V unless Pro is confirmed. Never exceed 13.2 V on Lite/Wide.
- [ ] Verify 3-in-1 cable pinout and polarity (VCC red, power GND black); inspect for
      shorts/bent pins; do not connect VCC to GND; set supply off before wiring; do not
      plug/unplug the 3-in-1 power connector while powered.
- [ ] Do **not** power from USB-C. USB-C is data/setup only. Leave UART RX/TX and S.Bus
      disconnected for the first pass (they are 3.3 V OSD/FC signals, not a console; if a
      USB-UART adapter is used later, it must be 3.3 V with common ground, never 5 V).
- [ ] Provide cooling and thermal monitoring (manual: metal shell hot; ground standby
      ~2.5 min Lite/Wide, ~20 min Pro and automatic over-temperature shutdown). Use a small
      fan/heat sink, monitor supply current/temperature, and keep each phase short.
- [ ] Host: Linux with `pyusb` and udev rule or root; DJI Assistant 2 closed (it claims
      interface 4 exclusively); only the air unit attached; note existing network
      interfaces; disable USB autosuspend for VID `2ca3` devices; choose a logging directory
      (e.g. `/tmp/o4-bench-<date>/`); avoid auto-mounting mass storage read-write.
- [ ] Have the stop conditions ready (§4.6). If the unit is unactivated, expect TX power
      limit and no need to activate/link for USB identity work; do not run Assistant update.

### 4.2 Gate 1 — power, enumerate, identify (read-only, no DUML writes/sends)

1. Set supply off; connect 3-in-1 VCC/GND; verify voltage/polarity at connector; set 9 V
   (or confirmed-SKU voltage) and current limit; power on; start `dmesg -w` on host; wait
   for boot; plug USB-C data cable into host (direct port preferred).
2. Enumerate only (**host-side read-only**; no vendor control requests):
   - `lsusb -v -d 2ca3:0020 | tee <log>/lsusb.txt`
   - record `dmesg` tail, USB bus/port path, `iManufacturer`, `iProduct`, `iSerial`,
     `bcdDevice`, configuration string, each interface class/subclass/protocol, endpoint
     addresses and packet sizes, whether interface 4 has `0x04` OUT/`0x85` IN.
   - Expected from §3.3: `2ca3:0020`, `bcdDevice 0x0504`, `iSerial`
     `123456789ABCDEF`, config `rndis,mass_storage,bulk,acm`, MI_00 RNDIS, MI_02 mass
     storage, MI_03–MI_07 `ff/43/01` (512 B), MI4 `0x04/0x85`, **no ACM/ADB**.
   - If PID/bcd/config/interfaces differ (or no enumeration), stop, record, check supply
     current/cable, and do not guess or send anything. Do not send vendor control requests
     (`0x41`, `0x42`, `0xC1`) or data-stage EP0 requests.
3. Optional passive RNDIS/mass-storage check (read-only): note interface addresses without
   flushing another `enx*`; if RNDIS is used later, configure host `192.168.42.1/24` on the
   correct DJI interface and leave other interfaces alone. Mount mass storage read-only or
   leave unmounted; never write to it without a separate gate.

### 4.3 Gate 2 — read-only DUML identity (plan)

Only `00/01` get-version and `00/4F` identity reads. **Do not use `exp_blackbox_rce.py`
(including `--probe`), `--scan`, `marker`, `--cmd`, or `--shell` in this gate.** Verify
before sending that the tool/script's frame hex matches the intended `(src,dst,0x00,id)`
and that every frame is read-only.

Planned commands (Linux, from `tools/duml`; run each with wire logging to the session log;
the CLI defaults `--source 0x2A`; use `--source 0x2A` to match the Assistant capture, and
if needed try `0x0A` only as a separate logged read-only test):

```sh
# PLAN ONLY — DO NOT RUN IN THIS TASK
python3 -m duml --source 0x2A --seq 0x2711 --timeout 1.0 version --target 0x1f
python3 -m duml --source 0x2A --seq 0x2712 --timeout 1.0 version --target 0x48
python3 -m duml --source 0x2A --seq 0x2713 --timeout 1.0 version --target 0x28
python3 -m duml --source 0x2A --seq 0x2714 --timeout 1.0 version --target 0x68
python3 -m duml --source 0x2A --seq 0x2715 --timeout 1.0 version --target 0x88
python3 -m duml --source 0x2A --seq 0x2716 --timeout 1.0 version --target 0x0f
python3 -m duml --source 0x2A --seq 0x2717 --timeout 5 listen
```

- Do **not** use `duml identify` unchanged: its target map (`0xBC`, `0x3C`, `0x1C`, ...)
  is goggles-specific, and `--xml` defaults to `0xBC`; it would send goggles addresses to
  the air unit rather than the air-side hosts.
- Record the decode of `00/01`: status byte, length byte, NUL-terminated name/version;
  `08:02` (`0x48`) returns `ZA530 AC Ver.01` (Lite) or `ZA5305 AC Ver.0` (Pro) plus module
  version bytes in reversed order; `0x1F` returns `ZA530 AC Ver.A` / `ZA5305 AC Ver.A`.
  `e0` means unsupported at that host; silence is not proof of absence.
- Identity XML (`00/4F`) is read-only but the public O4 capture describes a different
  chunk shape than our N3 decoder: requests `01 00 | n | 00 e8 03 00 | 00` for `n=0..7`,
  replies `00 | chunk_len | 20 | 7-n | 00 00 | data`, and only 1,824 of 2,080 bytes arrive
  (offset 1792 missing). **Do not rely on `DumlClient.identity_xml`’s N3 `[status][size
  u32][offset u32][data]` parser for the air unit.** Use a raw-frame logger, save the
  exact TX/RX bytes for all eight requests, and extract the `<dji>…</dji>` text by
  inspection/regex; verify the `za530` vs `za5305` and release version before any further
  action. The O3-only `00/4F` type-5 452-byte JSON descriptor is a candidate optional
  read-only query only after verifying the request bytes from a capture; do not sweep.
- Optional serial probe: `0x0803` `00/51 [04]` (public O4 capture) and/or `0x0804` serial
  getters from O3 are read-only; record but do not use the shared `iSerial` as unit
  identity.
- Capture passive pushes (`listen`) for a few seconds; record heartbeat/push frames and
  whether host `0x0A`/`0x2A` receives them. Do not answer pushes automatically.
- Stop this gate after identity + module/version + XML; preserve logs and hashes.

### 4.4 Gate 3 — optional `19/31` handler probe (NOT read-only; separate approval)

Only after Gate 2 identity is recorded and the operator explicitly accepts that the probe
runs `busybox df | grep <string>` via `system()` as root in `dji_services` if the handler is
present. This is a **root-attempt/DUML-send** action; it was not performed here.

```sh
# PLAN ONLY — requires explicit approval; --probe --send --yes transmits
cd tools/duml
python3 exp_blackbox_rce.py --dst 0x1D --src 0x0A --log-dir <session-log> --wait 1.2 \
  --probe --send --yes
```

- Note again: `--probe` without `--send --yes` still opens/claims MI4; do not use it as a
  completely passive operation. Run it with logging and only the air unit attached.
- Outcomes: `0xe8` = handler alive / shell ran (`df|grep` no match); `0x00` = handler
  accepted/ran (do **not** treat as command exit status); `0xd7` = exporter busy (wait,
  do not hammer; `--cancel`/`--stop` are also DUML payloads and only after deciding);
  `0xe0` = no handler at this route (do not immediately run `--scan`; reassess module/fw,
  route index, and whether a whitelist/alternate ID exists).
- If `e0` or silence or USB drops: stop, preserve the log, power-cycle only if needed, and
  do not sweep IDs or send vendor requests.
- Do not run `--marker`, `--cmd`, or `--shell` in the same step unless the operator has
  separately approved writing to `/blackbox`/starting a listener. Do not run `--scan`.

### 4.5 Gate 4 — first rooted capture (after handler confirms, separate approval)

Public O4 root material uses the same `19/31` payload to start
`/system/xbin/busybox nc -l -p 4444 -e /system/bin/sh` and connects from the host to
**`192.168.42.2:4444`** over RNDIS (configure a host address `192.168.42.1/24` on the
air unit’s interface first; do not use the tool’s stale `192.168.60.2` hint or flush other
interfaces). Public scripts `o4_spawn_o4.py`/`o4_root_and_adb.py`/`o4_usb_adb.sh` are
reference only, not run here; their ADB switch changes USB properties/composition and
should be a separate gate with a recovery plan. Do not use the public `/dev/mem` SELinux
flip (`0x011c5998`) at all: wrong builds/addresses can hang a unit with no known console.

Once a root shell over RNDIS is confirmed (`id`, `/proc/self/attr/current`, model), capture
in this order, streaming read-only output to host files (never write to the unit’s
partitions or boot images):

1. **Identity + system**: `uname -a`, `/proc/version`, `/proc/cmdline`, full `getprop`
   (filter for `ro.boot.*`, `ro.product.*`, `ro.build.*`, `ro.dji.*`, `secure_debug`,
   `verity`, `slot`, `persist.sys.usb`, `service.adb`, `pigeon`), `mount`, `df -h`,
   `/proc/partitions`, `ls -l /dev/block/by-name`, `/sys/firmware/devicetree`/model,
   `cat /proc/cpuinfo`, `dmesg` (if readable), `ip addr`, `ps -A`, `/proc/net/unix`
   (DUSS sockets), `/system/build.prop`, `/vendor/build.prop`, `/default.prop`.
2. **Identity XML / upgrade metadata**: `/system/etc/dji.json` (the air unit’s own route
   table and host/role map — highest-value file), `/data/upgrade/device_info.json` (module
   list, package names, antirollback/slot state), `find /data/upgrade /cache /data/dji
   /blackbox -maxdepth 3` listings, cached cfg/package files; capture hashes and stream
   copies rather than copying onto the unit.
3. **Firmware slots and partitions**: boot cmdline slot/verity/secure-debug/mp_state;
   `/dev/block/by-name` map; read-only dumps of `boot`, `system`, `vendor`, `odm` (if
   present), `blackbox`, `env`/`UNR0`, and any `boot0`/`boot1`/`normal`/`tos`/`scp` names
   that exist. Start with small metadata/hashes; stream large partitions over RNDIS
   (`dd if=… | nc …`) instead of writing on-device. If `unrd`/`unrd -S` exists, run only its
   read-only listing and record output; do not call any write subcommand.
4. **Radio die / modem profile**: `ls -la /vendor/modem_firmware/sparrow2/` and variants,
   `cat /cali/sdr/nvram/pigeon_current_type` (if present), `ls -la /cali/sdr/nvram`, copy
   `cp_nvram.bin`, `rf_nvram.bin`, `pwr.bin`, `amt.bin`, `share_info.bin`; hash all
   `ap.img`, `cp.img`, `dsp.img`, `l1c.img`, `scp.img`, `bootarea.img` (and note if they
   differ from the goggles archive). Check `/sys/bus/usb/devices` for an internal radio
   die (`2ca3:1020`/other), `dmesg` radio/usb lines, `/vendor/etc/init` and `dji.json`
   `bootctrl` entries. Do not flash or reset the modem; do not touch `cmpu_*`/OTP paths.
5. **Keys/certs/secrets (read-only listing/evidence)**: copy accessible certificate/key
   stores (`/data/dji` certs, `/data/misc/keychain`, `/data/misc/keystore`,
   `/system/etc/security`, `/vendor/etc`, `/etc/ftp.conf` if present, `/factory_data`,
   `/cali`, DUSS/device certs such as `device_cert.der` if found); record file names,
   permissions, hashes and relevant non-secret metadata; record boot/fuse state indicators
   (`ro.boot.flash.locked`, `verifiedbootstate`, `veritymode`, `/proc/keys` if readable).
   Do not dump OTP/efuse/RPMB or attempt key extraction/flashing; note that `UFIE`/`PRAK`
   decryption key material and log-export keys may be TEE/efuse-backed and unavailable to
   rootfs. Keep serial/keys out of shared findings; store raw evidence separately.
6. **Logs and telemetry leads**: `/data/dji`, `/blackbox/system/*.log`,
   `/blackbox/info/export_list.json` if readable (note LOGH re-encryption/crash footprint
   caveats from O3), `/system/lib64`/`/vendor/lib64` library listing for IMU/gyro/media
   paths (`za530_head_track_switch`), and `dji.json` telemetry config. Do not run log
   export or sweeps unless separately gated.

### 4.6 Recovery, stop conditions, and hard prohibitions

**Never send** (from O3/G3 evidence and public O4 captures):
- Upgrade/flash: `00/83`, `00/84`, `00/85`, `00/41` to `0x0802`; any firmware file transfer;
  any downgrade (Lite `0400` has `antirollback=1`; Pro recent builds have `2`; device
  RPMB/TEE gate is not tested).
- Reboot/kill: `00/0b` to `0x0801` (unauthenticated reboot, USB/RNDIS drop), `07/64`/`07/65`
  engineering-mode frames (killed O3 USB port), vendor control requests `0x41`/`0x42`/
  `0xC1`, data-stage EP0.
- Other: `00/54/0x30` md-upgrade (`set 0x54 id 0x30`) is unverified on the air side; no
  `--scan` sweep; no `/dev/mem` writes; no bootloader/fuse/OTP/RPMB writes; no writes to
  `/system`, `/vendor`, `/blackbox` outside a specifically approved capture path; no RF
  transmit/analog experiments in this session.

**Stop immediately** if: enumeration does not match §3.3; USB disappears or the port drops
after any operation; the unit gets too hot to touch, smells, or draws abnormal current;
the supply/voltage is uncertain; an identity response is unexpected/different SKU; or the
unit enters low-power/standby/thermal shutdown. Power-cycle with the bench supply off/on
and replug USB only after recording state; O3’s USB port-kill recovery ranged from 48 s to
93 min and sometimes required a replug. There is **no known air-unit recovery console**:
the goggles’ Sparrow2 BootROM `2ca3:0040` / LK `18d1:d00d` rescue path runs on an internal
die controlled by the AP (`sdr/sparrow2-architecture.md`), and the air unit has no
documented UART shell, no microSD boot on Lite, and no public teardown of test pads/flash.
If the unit bricks, stop and document; do not flash blind.

---

## 5. Open questions and risks (prioritised)

1. **SKU/firmware confirmation**: our two units’ exact `za530`/`za5305`/Wide mapping and
   current firmware must come from the unit identity XML/`00/01`; local bytes only prove
   Lite/Wide 0400 (`za530`) and no Pro package is present.
2. **O4 `19/31` handler at `0x1D`**: public single-repo claim only (Lite 0100–0400). Could
   differ on Pro, could be moved/whitelisted on 0400; do not assume `--dst 0x1D` works or
   that N3’s fw-0900 behavior generalises.
3. **Air-side `0x1D` role**: `0x1d00` (index 0) vs goggles `0x1d02` (index 2) is consistent
   with the packed-byte math, but the air unit’s own `dji.json`/role map is unread; O3
   `1d:00` was a file service, and the O4 public claim calls it blackbox RCE.
4. **RF DUML forwarding**: goggles `dji.json` has air routes, but `status: 0`/`hp` vs `v1`
   and lack of any public write-up mean “goggles-as-router” is unverified; only USB-C
   should be planned for the first session.
5. **PHY 60/80 MHz and 2.4 GHz**: N3 `za530_lite` L1C/L1C2 plaintext is available and its
   `bw_code` ladder includes code 7 (122.88 MSPS); resolve `CalFftSize`/bandwidth checks,
   whether 60/80 MHz is accepted by stock L1C/L1C2, and whether 2.4 GHz is blocked by
   hardware (FCC only 5.1/5.8, `no_sdr_2.4G`, antennas) or firmware. `za530_pro` L1C2 and
   the air-unit-side images still need a live dump.
6. **UFIE/PRAK**: no offline decrypt; `fw-0400za530/fw_0802.bin` is not plaintext. Keep
   failed-key output separate from real evidence.
7. **Gyro/telemetry**: only external `djmd` observations; sensor-initialization hypothesis
   is unproven. Capture original MP4, timestamps, stabilization settings, and a separate
   motion log before attributing an air-side defect.
8. **Recovery/thermal/power**: 9 V bench supply covers both SKU ranges only if the unit is
   confirmed to draw within a 3.7–13.2 V Lite/Wide or 7.4–26.4 V Pro profile; never exceed
   13.2 V on Lite/Wide or 26.4 V on Pro, never power via USB-C, and never ignore manual
   thermal/standby limits. No air-unit recovery console is known.
