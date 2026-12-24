# Wi-Fi on Goggles N3 (`ZV300`) — is it possible?

**Status: ⚠️ static RE of N3 `0900`/`1000` and G3 `1400` + FCC/manual checks.
No live chip probe on N3 yet.**

Short answer: **no stock Wi-Fi**, and there is no software switch to turn it
on. The N3 firmware explicitly says `HasWIFI = 0`, does not start
`dji_network`/WMS, and ships **without** the Unisoc UWE5622/Marlin3 kernel
drivers that every G3 build includes. An internal "revival" is only worth
testing if the WCN chip is actually populated and wired on the N3 board; the
USB/RNDIS/phone-relay routes are the realistic no-dongle options.

---

## 1. Stock N3 has Wi-Fi disabled in software

| Evidence | N3 (`ZV300`) | G3 (`ZV902`) |
|---|---|---|
| UI capability | `ZV300Glasses_HasWIFI()` @ `libew_gls.so` `0x06268310` → **returns 0** | base `DuGlassesGlasses_HasWIFI()` @ `0x060c44c0` → returns 1 |
| Boot module load (`product_config.sh`) | no `cfg80211`/`bluetooth`/`hci_uart` insmod; no WCN insmod; `setprop dji.network_service 0` | loads `cfg80211`, `ecc`, `ecdh_generic`, `bluetooth`, `hci_uart`; `setprop dji.network_service 1` |
| `/system/lib/modules` | **no** `uwe5622_bsp_sdio.ko`, `sprdwl_ng.ko`, `sprdbt_tty.ko` in any extracted N3 build `0112`–`1000` | all three present in every G3 build `0029`–`1400` (UWE5622/Marlin3 lite, `uwe2652_20a/unisocwifi/sc2355`) |
| Kernel vermagic (N3 `0900` vs G3 `1400`) | `5.4.123-rt59-g9f5c230d0af7-ab29024` | `5.4.123-rt59-g9f5c230d0af7-ab32055` (G3 WCN modules are built for this) |
| Media workmode | `wifi_share.supportable: false` | `wifi_share.supportable: true` |
| Live N3 network | `/sys/class/net` = `lo`, `rndis0` only; no `wlan0`, `/sys/class/ieee80211`, `/sys/class/bluetooth`, SDIO devices | `wlan0` when `sprdwl_ng` is loaded |
| User manual | Liveview Sharing = **USB-C to smartphone (DJI Fly)** or O4 broadcasting to another goggles; no Wi-Fi method | Wireless Streaming / Wi-Fi to DJI Fly |

`dji_network` (WMS) and the Wi-Fi/BT user-space stack (`hostapd`,
`wpa_supplicant`, `wifi_bt_bss_mgmt.sh`, `start_wifi_hostapd.sh`,
`libwifieut_m3.so`, `libWorkModeWifiBroadcast.so`) exist in both trees; N3
simply never starts the network service (`dji.network_service 0`,
`feature_wifi_dont_start: 1`).

## 2. Is the WCN chip physically present? Unresolved, probably not

Mixed clues:

- **For presence**: N3 `root_vendor` contains a **N3-specific**
  `connectivity/firmware/wcnmodem.bin` (`947,120 B`, Marlin3 lite
  `MARLIN3_19B_W22.29.2` vs G3 `MARLIN3_20A_W23.53.5_DEBUG`), its own calibrated
  `wifi_board_*.ini` (Section 5 frequency compensation differs from G3), BT
  configs, and `wms.json` has `ssid_prefix: "DJI-ZV300-"`. That is more than a
  pure G3 leftover and hints the vendor image was at least prepared for a
  Marlin3/WCN part.
- **Against presence / usability**:
  - FCC ID `SS3-TKGSM24` certifies **no 802.11 WLAN**. Grants are 15C
    `2402–2474` GFSK + `2403.5–2469.5` 2.4G SRD (1.4–60 MHz SISO/MIMO, the DJI
    link) and 15E `5157–5245` / `5727.5–5847.2` 5G SRD; no Wi-Fi channels/802.11
    modes.
  - FCC antenna datasheet for `ZV300` lists four antennas (`Ant0`–`Ant3`), all
    5.8 GHz linear — no 2.4/5 GHz WLAN antenna set.
  - No WCN kernel driver is shipped for the N3 kernel (vermagic differs from
    G3, so G3's modules do not load as-is); the N3 kernel likely also lacks the
    `sprd,uwe5622-wifi` / `unisoc,uwe_bsp` DT nodes and power/reset GPIO setup
    the driver needs.
  - `wms_feature.json` has `feature_wifi_dont_start: 1` on both, but G3 also has
    `feature_wms_at_gnd`, `feature_glass_ap_fix_channel`,
    `feature_lower_wifi_bandwidth`; N3 lacks those.
  - Manual only documents wired USB liveview sharing or O4 broadcast.

So the WCN files may be shared-platform leftovers / factory calibration data;
do not assume a usable Wi-Fi PHY is on the N3 board.

## 3. What "magic" would actually be required

1. **Live probe first (cheap, read-only):** on rooted N3 check
   `/proc/device-tree` (or `/sys/firmware/devicetree/base`) for
   `sprd,uwe5622-wifi`, `unisoc,uwe_bsp`, `sprd,gnss_common_ctl`, WCN power/reset
   GPIOs, and look at FCC internal photos / open the board for a Marlin3/UWE5622
   chip near a 26 MHz crystal and antenna feed.
2. **If the chip and DT nodes exist:** try G3
   `uwe5622_bsp_sdio.ko` + `sprdwl_ng.ko` (copy to `/data`, patch vermagic
   `ab32055`→`ab29024` — same length — only if kernel ABI/symbols match; there is
   no N3 build of these modules), load, then start WMS / hostapd manually.
   Risks: kernel panic, no antenna/cert, likely probe failure if DT/power GPIOs
   are missing. Keep it volatile and backed up; bench practice applies (lowest
   power / dummy load), and remember there is no 802.11 certification or WLAN
   antenna path.
3. **If the chip/DT are absent:** no internal software route. External USB-C
   Wi-Fi dongle is the only "real Wi-Fi" option, and needs a driver module for
   the N3 `5.4.123-ab29024` kernel (cfg80211/mac80211 are present, but a
   per-chip USB driver is not) plus OTG host mode.

## 4. Practical no-dongle alternatives

- **USB RNDIS / ADB network:** stock N3 exposes RNDIS (`192.168.60.2`) in PC
  mode; the rooted `acm,adb` composition exposes ADB. The existing E420Z-style
  N3 `zv900_app_liveview_chn` tap (`TCP 5571`) or ADB forwarding gives
  1080p60 H.264 to a PC/phon without Wi-Fi on the goggles.
- **Phone/PC as relay:** connect N3 over USB-C to a phone/PC (AOA app-liveview
  or RNDIS/ADB), let the phone/PC join Wi-Fi/hotspot and relay the stream
  (browser/RTMP/RTSP). This gives wireless viewing for friends without adding
  any radio to the goggles.
- **O4 broadcasting:** the N3's built-in way to share liveview wirelessly is
  O4 broadcasting to a second goggles (not DJI Fly, and not available in analog
  mode without an O4 aircraft link).
- **Sparrow2 as a Wi-Fi radio?** Not realistic for Wi-Fi: it is a 5.8 GHz SDR
  (TXDFE is writable in the opt-in `ODJI_TX_ENABLE=1` build; the default hook
  build guards it, and CP-owned TDD/FEM/calibration are still open — see
  [`../sdr/tx-path.md`](../sdr/tx-path.md)) with no 802.11 PHY/MAC stack; the
  1403 2.4 GHz part is narrowband GFSK, not Wi-Fi. A custom OFDM link between
  two goggles is a separate TX research project, not Wi-Fi.
