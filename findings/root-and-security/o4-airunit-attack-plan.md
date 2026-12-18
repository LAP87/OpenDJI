# O4 Air Unit / O4 Air Unit Pro — root attack plan

**External validation, 18 December 2026 (EXTERNAL).** The [Tinkerglass compatibility report](https://github.com/tinkerglass-org/tinkerglass/blob/54580352ef7a42bbf03ff796253b9d0e5a184f7e/docs/safety.md)
records hardware work on an **O4 Air Unit (`za530`, fw `01.00.0400`, build `10.00.17.07` `29696`)**:
DUML `ZA530` beacon detection, a headless session gated by `bypass_key 200`, and **session ADB through
the stock `dji_blackbox` log-export command (`19/31`, recon-gated)**, with the gadget re-enumerated
with ADB (2026-12-15). Read-only checks the same day read `selinux_state` at `0x11c5998`
(`0x01000100`), `bootmode=0`, `/vendor` 48 MB free ext4 and `UDC=f9100000.usb`. RAM session, USB mode
switch and boot start on air-unit hardware are **not yet validated** there (`boot_start: false`).
The same report separately validates **goggles** running the O4 Air Unit Pro radio image set
(`za530_pro`); that is a different device and must not be extrapolated to the Pro air unit.

Scope: the air side of the O4 generation — DJI O4 Air Unit, O4 Wide Air Unit and O4 Air Unit Pro.
The goggles tooling transfers directly: the air unit's USB pipe is byte-identical to the goggles'
PC mode.

Status: **the root vector is EXTERNALLY validated on air-unit hardware; everything in this document
that OpenDJI itself ran is still HYPOTHESIS.** No command in this document has been executed against
air-unit hardware by this project. The local measurements behind it are the goggles-side route tables
and the transport behaviour.

Evidence labels ([reading the evidence](../README.md#reading-the-evidence)): **LIVE** measured on
physical hardware · **STATIC** derived from artefacts in this repository · **EXTERNAL** vendor filing,
vendor documentation or third-party report · **HYPOTHESIS** untested here.

---

## 1. Targets and naming

| Retail name | Air-unit identifiers | Retail fw (2026-07-02 RN) | Notes |
|---|---|---|---|
| DJI O4 Air Unit / O4 Wide Air Unit | FCC model `DF3L2904`; package module `za530_0802_…`; goggles modem profile `za530_lite` | `01.00.0400` | one firmware covers both SKUs |
| DJI O4 Air Unit Pro | FCC model `DF3P2904`; package module `za5305_0802_…`; goggles modem profile `za530_pro` | `01.00.07.00` | 1200 mW TX level, microSD, antirollback on recent builds |

Evidence: `DJI_O4_Air_Unit_Series_Release_Notes` (2026-07-02) lists those versions; Assistant 2 packages are
named by module, e.g. `za530_0802_v10.00.14.45_20250528.ar0.pro.fw.sig` and
`za5305_0802_v10.00.16.20_20260313.ar2.pro.fw.sig`. Module `0802` is the air-side E3T system module —
the same role the goggles' `2805` plays (goggles stage `zv902_2805_v10.00.62.24_…ar0.pro.fw.sig` in
`/data/upgrade/device_info.json`). **Naming domains — do not conflate.** `za530_lite` / `za530_pro` are *modem profile* names inside
goggles rootfs (`/vendor/modem_firmware/sparrow2/…`), the names Tinkerglass and Raven use;
`za530_0802_…` / `za5305_0802_…` are the *air-unit system package* names in Assistant 2; `DF3L2904` /
`DF3P2904` are the FCC model numbers. Earlier revisions of this document used `za530` / `za5305` for
the air units, which collides with the goggles profile names. Which retail SKU maps to which package
module is still **HYPOTHESIS** until the unit's own identity XML is read (§4.2).

The air units have their own filings, and they are **not** the SDR-2 radio plan: `SS3-DF3L290424`
(O4 Air Unit, model `DF3L2904`, granted 2024-11-29) and `SS3-DF3P290424` (Pro, `DF3P2904`, 2024-12-06),
both 15E only — 5.1 G `5157–5245` and 5.8 G `5730.5–5844.5`, **no 2.4 GHz, no DFS**, bandwidth modes
**10/20/40/60/80 MHz** on a 1 MHz grid, `0.042 W` (Air Unit, 1TX/1RX, single I-PEX antenna, 1.5 dBi) and
`0.085 W`-class (Pro, 2TX/2RX, circular-polarisation antenna, −0.5/+0.5 dBi). So the "SDR Transmission 2
is an O4 air unit inside" claim is about the **SoC/board**, not the RF contract: `2ANDR-DST2501` adds
2.4 GHz, the two DFS bands, and four antenna ports on top of the same silicon. Do not use the DST-2
tables as O4 truth — use the SS3 test reports (UL `4791502181-1-RF-1` / `-5-RF-1`).

The 60/80 MHz modes are the interesting delta: the goggles L1C table stops at `bw_code 6`
(61.44 MSPS = 40 MHz), so an O4 air unit must carry at least one more code. That alone justifies the
effort — it is the missing piece behind the manual's "60 MHz with Goggles 3" note.

## 2. Established interfaces

| Surface | Fact | Status |
|---|---|---|
| Silicon | main SoC **`E3TB`** (house-marked BGA, metallised die) + radio SoC **`S2BH / V20R01 2415 / P44W7.00`** (S2/"Sparrow 2" family) + **CXMT `CXDB3AAM`** DRAM; the Pro board carries the same trio. No discrete eMMC/NAND/UFS is visible on either side of either board — flash is PoP-stacked or under the shield, so storage stays unknown until teardown | EXTERNAL (FCC internal photos, public since 2025-05/06) |
| Power | the unit is **not USB-powered**: DC `3.7–13.2 V` (Air Unit) / `7.4–26.4 V` (Pro) arrives on the 3-in-1 cable; USB-C is the setup port only | EXTERNAL (grant and manual) |
| USB | `2ca3:0020`, `bcdDevice 0x0504`, config string `rndis,mass_storage,bulk,acm`; vendor bulk `ff/43/01` on **interface 4, EP 0x04/0x85** — the same DUML pipe as the goggles' PC mode | EXTERNAL (third-party capture); the transport is LIVE on the goggles |
| No ADB, no ACM shell | stock composition carries no `adb` function; `adbd` exists on the rootfs but is not started | EXTERNAL |
| Firmware update | DJI Assistant 2 (Consumer Drones Series) over that USB-C port; radio-mode/region also set from there | EXTERNAL (manual §2.1/§4.3) |
| Serial | the 3-in-1 cable exposes `UART RX/TX` (MSP DisplayPort to a flight controller, 0–3.3 V) — a UART into the unit, but not a shell | EXTERNAL (manual §4.5) |
| Firmware container | `IM*H` v2, type `E3T`, auth `PRAK`, enc `UFIE`, one chunk, RSA-3072 signature; payload fully encrypted (7.95 bit/byte, no magic) — no public extractor, published `PRAK-2021-09`/`UFIE` keys fail | EXTERNAL |
| Package host | `mydjiflight.dji.com` (`/getfile/getallfile`, `/download`, `/firmware`) serves packages without a login | EXTERNAL, single source |

Consequence: the air unit is reachable with `tools/duml` unchanged; only the DUML destination changes.

## 3. Attack surfaces, ranked

### A. `dji_blackbox` `19/31` over USB — one frame, already proven on goggles
`bb_event_cb_log_export_ext` builds `"busybox df | grep <attacker string>"` and runs it in `system()`.
The goggles entry is `src 0x0a → dst 0x5d`; the O4 air unit reportedly answers **dst `0x1D`**
(`za530`, fw `0100`–`0400`, root as `u:r:dji_services:s0`). Payload, reply codes (`00`/`d7`/`e0`/`e8`)
and the USB pipe are unchanged. The claim is EXTERNAL and, as of 2026-12-15, **validated on
air-unit hardware** (banner above); the code, addresses and payload layout match the goggles
measurements (LIVE), which is why this surface heads the list.

Payload and gating details corroborated by that validation and by the N3 port (EXTERNAL): `payload[1]`
must be `0x02` (the v2 path is the one that calls `system()`), the length byte non-zero, and the copy
stops at NUL. The unlock is **recon-gated** and runs one inert script in `/data/dji` that retoggles
`sys.usb.config` and reverts at power cycle. Firmware gate: N3 `01.00.1000` added a character
whitelist to the export paths, so probe in two steps (`foo`, then `foo;true`) before assuming
metacharacters survive on an unknown build.

**Three different sweeps — do not conflate:** command-id (cmd_set `0x07`, ids `0x60..0x6f`, receiver
`0x1b`, the G3 ADB-enable service command, ids move per build), cmd_set/cmd_id (`--scan`), and
destination (`--dst-scan`). Also note that `0x15/0x31` in some goggles documentation is cmd_set `0x15`
(the MCU head-attitude stream), **not** the `0x19/0x31` blackbox export used here.

**Fallback if `19/31` is gated on an air unit (HYPOTHESIS):** the G3 ADB-enable service command —
cmd_set `0x07`, ids `0x60..0x6f`, receiver `0x1b`, payload `01`, sender `0x2a`, USB disconnect as the
success signal — retargeted at the air-side system module (wire `0x28`/`0x48`). Untested on air
hardware; the validated unit used `19/31` instead.

Wire-address math cross-checks it: `packid = ((index & 7) << 5) | (machine & 0x1f)`, so the air router's
`0x1d00` blackbox host is `0x1D`, `0x0801` is `0x28`, `0x0802` (upgrade centre) is `0x48`, `0x0803`
(serial) is `0x68`, `0x1f00` is `0x1F`, `0x0f00` is `0x0F` — matching the third-party capture, which
noted `0x28`/`0xe0` re-routing to `08:01`.

### B. Goggles-as-router (no cable to the air unit)
The G3 `dji.json` (LIVE pull, `fw 01.00.14.00`) carries air-side routes, so a rooted goggles can
address the air unit over the link:

| pack-id | target | index | channel | where |
|---|---|---|---|---|
| `0x82`, `0x86` | `ve_air` | 2, 6 | `bulk` | `system_service/mb_route_table/system` |
| `0xf2` | `s_to_p_air` | 2 | `bulk` | same |
| `0x81`, `0x95`, `0x97` | `ve_air`, `vt_air`, `vt_air` | 1, 5, 7 | `wl` | `lte_service/mb_route_table/lte` |
| `0xe0`, `0xe1`, `0xe2` | `vt_gnd` | 0, 1, 2 | `bulk` | `system_service` (ground end of the same link) |

`sub_devices/eagle` in the same file confirms the air-side personality (`eagle` = E3T air subsystem,
`gfsk_agent_host_id → vt_gnd/3`). This is the fallback if the wired path is gated, and the only route to
a *linked, flying* air unit. Note that the G3 boot state of 2026-12-11 refused the in-context vectors — reaching
the air unit through the goggles assumes a boot state where `duss_shell`/`mb_ctrl` still work
(see `g3-mb-route-map.md`).

### C. Update chain
`0x0802` is the air-side upgrade centre; the USB update sequence in the external capture is
`00/83` enter upgrade → `00/84` announce+size → `00/85` flash — i.e. plain DUML file transfer to a
service that then writes flash. Two sinks already proven on the goggles are worth probing on the air
side once a service-domain shell exists: `swarm_md_upgrade_task` (`/blackbox/system/md_upgrade.zip` →
`upgrade_script.sh` as root, no signature check) and `agent_internal_script_upgrade`
(`/data/upgrade/temp.zip` → `tar -xvf` → `upgrade.sh`). The air unit links `libeagle_md_up.so`
(per its `cfg.sig`), which is the same family of code path.

### D. Board / die level
The S2 ("Sparrow 2") die is the same family driven on the goggles (`2ca3:1020`, BootROM
`2ca3:0040`, LK `18d1:d00d`), so `tools/safe-restore/rescue_die.py` is the recovery path — but the air
unit has no exposed console, no microSD boot, and (for the Pro) an unexamined eMMC. The chip
markings are known from the FCC internal photos (§2); the flash vendor and the test pads are not — do not
plan an eMMC-level experiment before the pads are photographed.

## 4. First bench session (~30 min, read-only until step 3)

### 4.1 Enumerate
```sh
lsusb -v -d 2ca3:0020 | tee /tmp/airu_lsusb.txt   # bcdDevice, iConfiguration, IF4 ff/43/01 present?
dmesg | tail -40                                    # attach/rebind sings the same tune as the goggles?
```
Record `iSerial`, `bcdDevice` and whether interface 4 exists. A goggles in `acm,adb` also shows up as
`2ca3:0020`, so check the interface list, not the VID/PID.

Bench power first: USB-C does not power the unit. Feed it through the 3-in-1 cable — `9 V` (Air Unit,
range 3.7–13.2 V) or `17 V` (Pro, 7.4–26.4 V) — *then* plug USB-C into the host. Expect the device to
disappear when the DJI host software is not attached if it times out; keep a second `dmesg -w` running.

### 4.2 Identify
```sh
cd tools/duml
python3 exp_blackbox_rce.py --dst 0x1D --probe        # dry run: prints the frame, sends nothing
python3 exp_blackbox_rce.py --dst 0x1D --probe --send --yes
```
`0xe8` = handler alive (shell ran), `0x00` = injected command ran, `0xe0` = no handler at that address,
`0xd7` = exporter busy (clear with `--cancel` / `--stop`). If `0xe0`, relocate with `--scan`, then
`--dst-scan` (window `0x00..0x3f` by default, `--dst-from`/`--dst-to` to narrow it) — the blackbox
pack-id is 8-bit and per-build.

Identity (module name + version, needed to confirm `za530` vs `za5305`): read the air-side identity/upgrade
hosts `0x1F`/`0x48` with `00/01` and the `00/4F` XML chunks, exactly as `duml identify --xml` does for the
goggles' `0xBC`.

### 4.3 Root + shell
```sh
python3 exp_blackbox_rce.py --dst 0x1D --marker --send --yes
python3 exp_blackbox_rce.py --dst 0x1D --cmd "foo;id > /blackbox/system/odji_id.txt" --send --yes
```
Then the ADB composition switch on-device (goggles `boot-adb.sh` equivalent): kill any on-device `adb`
client first, `setprop service.adb.root 1`, `setprop sys.usb.config none`, then
`setprop sys.usb.config rndis,mass_storage,bulk,acm,adb`, and wait for `init.svc.adbd=running` +
`/dev/usb-ffs/adb/ep2`. The external report documents this sequence because a running `adb` client
holds port 5037 and `adbd` aborts. Air-side RNDIS is `192.168.42.x` (not the goggles' `192.168.60.x`).

## 5. Payload: what the first rooted session must capture

1. `/proc/cmdline`, `/proc/version`, `getprop`, `mount`, `cat /proc/partitions` — boot state, verity,
   secure-debug and fuse flags; the air side has never been measured.
2. `/system/etc/dji.json` — the **air unit's own** route table (domains, roles, peer map). This is what
   turns "0x1D works" into a full service map, and it is the file that lets an analyst re-derive host
   ids for any firmware revision.
3. `/data/upgrade/device_info.json` + the staging dirs — module list, package names, `antirollback`.
4. Partition dumps (read-only, `dd` → `/blackbox` or over netcat), starting with `boot`, `system`,
   `vendor`, `odm`, `blackbox`, and the `env`/`UNR0` KV.
5. Radio/PHY parameters: `pwr`/band tables and the TX power level map (25/50/100/200/400/700 mW here,
   1200 mW on the Pro, 0.5 dB steps, ±6 fine-tune). Highest-value item is the air-side `bw_code` table.
   **Offline status (STATIC, 2026-12-18, `findings/o4/pigeon-o4-phy.md` §7 on the sibling branch
   `research-o4-phy`, not yet merged into `main`):** the
   goggles rootfs already carries the air-unit modem profiles — `za530_lite dsp.img` is byte-identical
   to the N3 Sparrow2 `dsp.img`, while `za530_pro dsp.img` and `za530_lite l1c.img` are sealed under all
   six public TBIE keys. The L1C2 layer that would carry the 60/80 MHz `bw_code`s sits inside that
   sealed set, so this table needs a **live dump over root ADB**, not offline extraction. The wider-mode
   command path is `CMD_SET_BW_EX` (cmd `16`, magic `0x0D1B0003`; `CMD_SET_BW` accepts only `{4,5}`),
   per `analog-intake-chroma-snr.md`.
6. `/data/dji`, `/blackbox/*.log` — the air-side services' own logs (same trick as `g3-mb-route-map.md`).

## 6. Constraints and risks

- **`IM*H`/`UFIE` + RSA-3072 means no offline repack.** The unit is the only decryptor: plan on live
  extraction, not on patching a downloaded package.
- **Antirollback.** `0400` on the Lite is reported to flip `antirollback` to 1 (and the Pro's current
  `cfg.sig` already carries 2). Flashing an older package after that is refused, so never "test" a
  downgrade on a unit that matters.
- **SELinux permissive is not available on `za530` (EXTERNAL, validated 2026-12-15).** The byte at
  `0x11c5999` only drives `getenforce`; the AVC enforces independently, the kernel re-sets the byte and
  `setenforce` is denied to `su` and `dji_services` alike. The working path is
  `su → runcon u:r:dji_services:s0`, which in that domain allows `/vendor` rw/ro remounts, `/data`
  writes, tmpfs mounts, `setprop` (`sys.usb.config`) and exec of `vendor_file` binaries — all validated
  on the air unit. Do not run the public `/dev/mem` flip at `0x011c5998` expecting permissive. A
  signature-guarded variant exists for goggles (N3 `0x17b6648` / `0x17e6888`, read-verify-write with a
  known word signature); its addresses are not transferable to an air unit.
- **No recovery console.** Brick recovery = die BootROM rescue + Assistant 2. Photograph the board and
  find the pads before any flash-level experiment.
- **One frame at a time.** Log every TX/RX (`--log-dir`), keep the marker files, and never write outside
  `/blackbox` until the boot chain is understood.

## 7. Open questions

- Module name of the two bench units (`za530` vs `za5305` vs a `Wide` variant) — identity XML, §4.2.
- Does the Pro's blackbox sit at the same pack-id `0x1D`? The validated unit is the Lite (`za530`,
  fw `01.00.0400` build `29696`); the Pro (`za5305`) is untested — hence `--dst-scan`.
- Is `dji_blackbox` reachable **over the air link** (goggles → air), or only over USB? Surface B assumes
  the router forwards it; nobody has published that.
- Where does the air unit cache its own OTA package? (A pre-root extraction would remove the need to
  dump flash at all.)
- Is the `60 MHz` bandwidth of the O4 + Goggles 3 an air-side mode or a goggles-side demod setting?
  Partly answered offline (STATIC): the Pigeon X450 numerology cluster tops out at FFT `4096`, the
  40 MHz / 61.44 MSPS class, or 80 MHz at doubled subcarrier spacing — see
  `findings/o4/pigeon-o4-phy.md` §2 (sibling branch `research-o4-phy`, not yet in `main`). Which side
  owns the mode is still open.
- Which `bw_code` values back 60/80 MHz? The table lives in the sealed L1C2 image (§5), so the answer
  needs a live dump; whether the goggles L1C accepts those codes is untested (`CMD_SET_BW` rejected
  `bw=3` on a G3 during idle scan, and `CMD_SET_BW_EX` is the wider path).
- The O4 pair carries DJI's S2 die but is certified 5.1/5.8 G only, while the same die reaches 2.4 G and
  the DFS bands on DST-2. Is that a hard RF limit (PA/filter population) or a firmware band mask? The
  answer decides whether an air unit can ever be pointed at the goggles' 2.4 G / 5.5 G channels.

## 8. Overlap review against ODJI builds, Tinkerglass, Raven and local scratch (2026-12-18)

Read-only survey; no repository was modified. Verdicts use the labels above.

| Source | Newest work | Verdict for this plan |
|---|---|---|
| Tinkerglass `main` `fc4bd88f` (2026-12-09), upstream `6e9e7803` (2026-12-12), PR125 `4038b726` (2026-12-12) | SDK/mod metadata, settings sounds, analog weak-signal and the PR125 search-window rework — all **goggles-side** analog receiver development | **No duplication** of the root vector. REUSABLE: DUML host framing (`host/core/src/duml.ts`), the `sys.usb.config` mode-switch machinery, the iface-4 `0x04`/`0x85` pipe, and the Sparrow2 radio loader (GPIO reset → `2ca3:0040` → fastboot `18d1:d00d` → `2ca3:1020`, 12 `modem-sparrow-*` partitions). Their `za530_pro` work is goggles hardware, not an air unit. |
| Raven (`raven-clone` `f118ed2`, `raven-n3` `6e009f9`, `raven-e` `74a2c94`, `raven-webflasher` `3102945`, `flasher` `98c35b1`, `gxvrx` `6d7d1e8`) | standalone runtime, N3 port notes, quad-fusion lessons, guarded devmem, ADB-enable cmd-id sweep, N3 session ADB — all **goggles** (G3/N3) | **No duplication** of the air-unit vector. REUSABLE: the `adb kill-server` / port-5037 rationale, the signature-guarded devmem pattern, the `0x07` ADB-enable sweep shape (fallback above), and the stock-recovery trick (agent off → `gpio0` reset → agent on). Their `za530_lite`/`za530_pro` names are goggles modem profiles (see §1). |
| Sibling O4-PHY thread (`research-o4-phy`, worktree `/home/lenny/.vibe/worktrees/OpenDJI-9e6bc64f0c21/research-o4-phy`) | Pigeon X450/X451 offline PHY pass and the air-unit profile key status | **Complementary, not duplicate.** Its §7 profile-key status is folded into §5 above; its numerology cluster answers part of §7. Branch naming collides with this thread's `research/o4-phy` — flagged for the owner, not renamed here. |
| ODJI build dirs (`raven-work/odji-build`, `odji-final`, `odji-final2`, `odji-final3`, `odji-usb-rebase`) | empty directories, mtimes 2026-12-12 18:16–20:25 | **Nothing to compare.** No content, no commits. |
| Local scratch (`raven-work/`, newest files 2026-12-17) | migration helper scripts (`relocate.py`, `split_log.py`, `map.json`), bench logs | Housekeeping for the #89 restructure; no air-unit content. Raw bench evidence there is **not** preserved in git — re-capture if needed. |

**Contradiction resolved:** an earlier revision of this document treated `za530`/`za5305` as air-unit
module names. The goggles-side projects use `za530_lite`/`za530_pro` for modem profiles, and the
validated air unit identifies as `za530` with package module `za530_0802_…`. §1 now separates the three
naming domains.
