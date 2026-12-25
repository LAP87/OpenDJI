# N3 USB-C OTG host, built-in USB drivers and VBUS baseline (Phase 4.3)

[Digital video](README.md) · [USB host driver options](usb-host-driver-options.md) · [OTG host notes](../protocol/otg-host-and-field-control.md) · [N3 SD-OS probe](../firmware/n3-sdos-probe.md)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024`; stock Enforcing slot 2, boot_id `1f995947-2f49-4a4a-9ddc-471357b85a5f` |
| Companion bench | Orange Pi 5 (Armbian, `6.1.115-vendor-rk35xx` aarch64, 12 V supply) as temporary USB-C gadget; original host DTB restored after the run |
| Date | 2026-12-22 |
| Method | **STATIC/REPLAY** N3 retail DTS, decompiled `dji_sys`, N3 kernel `Image` disassembly, `kheaders` `autoconf.h`; **LIVE** read-only N3 USB/OTG census ([`tools/field/n3_usb_census.py`](../../tools/field/n3_usb_census.py)); two controlled cable-swap host windows with a bounded read-only N3 watcher and an OP5 gadget-side watcher; all temporary files/gadgets removed afterwards. No sysfs writes, no module loads, no OTG Mobile setting change, no `/system` or `/vendor` writes. |
| Evidence | **LIVE** read-only baseline, automatic host-role transition, external xHCI enumeration, built-in `cdc_acm`/`cdc_ether`/`rndis_host` binding and clean return to peripheral; **STATIC** DT/control/ABI map; **UNMEASURED/HYPOTHESIS** exact VBUS voltage/current, UVC capture and missing-chip drivers |

## 1. N3 hardware and DT wiring

N3 has two DWC3 controllers with distinct roles:

- **External USB-C = USB0 `usb@f9100000`** (`soc/ahb@f0000000/usb@f9100000`): `dr_mode = "otg"`, `usb_id = <0>`, `dji,sw_otg`, `dji,otg_phy = <4>`, PHY `usbphy@f9311000`; `typecotg@f910c000` compatible `dji,typec-otg`, `usb_id = <0>`, `status = "okay"`. Live: `f9100000.usb -> dwc3`, `f9311000.usbphy -> dji_composite_phy`, `f910c000.typecotg -> typec-dji-otg`, UDC `f9100000.usb` (`g1`, `configured`, `high-speed`). Kernel config: `CONFIG_USB_DWC3_DUAL_ROLE=1`, `CONFIG_USB_DWC3=1`, `CONFIG_TYPEC_DJI_OTG=1`.
- **Internal host = USB1 `usb@f9000000`** (`soc/ahb@f0000000/usb@f9000000`): `dr_mode = "host"`, `usb_id = <1>`, PHY `usbphy@f9310000`; `typecotg@f900c000` is `disabled`. Live: `xhci-hcd.1.auto` hosts root hubs `usb1`/`usb2` and the internal radio die `2-1` `2ca3:1020` (`C5`, 5000 Mbps, 11 vendor interfaces).
- Both DWC3 host instances already exist in device mode as `xhci-hcd.0.auto` (external USB0) and `xhci-hcd.1.auto` (internal USB1); only USB1 has root hubs while USB0 is peripheral.

There is no standard Type-C class, TCPM, extcon or role-switch DT node. `/sys/class/typec` is absent on N3 and `/sys/class/extcon` is empty. The custom driver creates `/sys/class/typec_usb_0/typec_usb/` with `otg_state`, `otg_state_str`, `attach_state`, `vbus_state`, `cclogic_irq_state`, `reset_state`, `waiting_for_supplier`.

There is **no 5 V VBUS regulator** in the N3 DT and live `/sys/class/regulator` lists only 9 regulators (highest is `sgm3804_vpos/vneg` 2.4 V, `apsd-vdd` 3.3 V). `/sys/class/power_supply` is empty. `dji_typec_otg_set_vbus` is a no-op in static disassembly and `vbus_state` has no registered CC-chip GPIO; **never write `vbus_state`, `reset_state` or `cclogic_irq_state`**.

## 2. `otg_state` semantics and N3 control paths

Static disassembly of the N3 `0900` kernel (`set_otg_state` @ `0xffffffc01069c940`, state worker `otg_notifier_fn` @ `0xffffffc01069c3ac`):

| Sysfs write (action) | Read `otg_state` (state index) | `otg_state_str` |
|---:|---:|---|
| `0` | `1` | `idle` |
| `1` | `3` | `peripheral` / `attach_state=as_ufp` |
| `2` | `9` | `host` / `attach_state=as_dfp` |

Values >2 are rejected by `set_otg_state` (`user change otg state error`); nonzero writes are also rejected while state is `14` (`as_mfi`) or `15` (`as_mfi3`). Other read-only indices are `14 as_mfi`, `15 as_mfi3`, `16 suspend`, `17 resume`, `18 idle_suspend`; `attach_state` is `1 not_attached`, `3 as_ufp`, `9 as_dfp`, `14 as_mfi`, `15 as_mfi3`.

Live stock read-only baseline (2026-12-22, `tools/field/n3_usb_census.py --live`):

```text
otg_state=3  otg_state_str=peripheral  attach_state=as_ufp
vbus_state=1 cclogic_irq_state=0 reset_state=0 waiting_for_supplier=0
UDC f9100000.usb state=configured function=g1 current_speed=high-speed
```

**Writing the read value back is wrong**: restoring `peripheral` requires writing `1`, not `3`. [`tools/keep_awake.sh`](../../tools/keep_awake.sh) captures the read value (`3`) and writes it back; N3 `0900` rejects that write, so the script is not a valid N3 `otg_state` hold (it was written from G3 observation). Do not run it during N3 host tests.

`dji_sys` `sys_ac103_usb_control(value,index)` builds `echo <value> > /sys/class/typec_usb_<index>/typec_usb/otg_state`. The stock `ac103_change_usb_debug_mode` path is **not** an external-host switch:

- It first calls `sys_ac103_usb_control(2,1)` (internal `typec_usb_1` = host), aborts if that shell write fails, then calls `sys_ac103_usb_control(1,0)` (external `typec_usb_0` = peripheral) and polls USB connect for ~30 s.
- Live N3 has only `/sys/class/typec_usb_0`; `typec_usb_1` is absent (the `typecotg@f900c000` node is disabled), so the first write likely fails/aborts.
- `/data/usb_debug` already exists on this stock unit (dated 2026-11-29, 0 B) and selects that debug path on charger events; it does not switch external USB0 to host.
- The decompiled MCU selector path `0x1301` selector 1 (`ac103_mcu_sm_host`) calls `sys_ac103_usb_control(2,0)` (USB0 host) only when `DAT_2a0a14` is authenticated, whose flag is set after a successful `sys_ac103_usb_control(2,1)`. Direct `otg_state=2` (or the hardware/role auto transition below) is the practical route.

## 3. Live host-mode windows (N3 ↔ Orange Pi 5 gadget)

The OP5's current host DTB (`rk3588s-orangepi-5.dtb`, MD5 `e5f17fdc3b6d1ceb1b335c9633904ede`) has `usb@fc000000 dr_mode = "host"`; debugfs `mode=device` is ignored unless `dr_mode=otg`. The OP5 already had a backup `rk3588s-orangepi-5.dtb.bak-20261209` (MD5 `59594d8ada2e16426382f1bcbb303ee8`) with `dr_mode = "otg"` (the older `.dtb.orig` also has `otg`). It was temporarily copied over the active DTB, OP5 rebooted, and restored/re-verified afterwards.

OP5 gadget setup (ConfigFS, RAM only): `idVendor 0x1d6b`, `idProduct 0x0104`, product `OP5 N3 USB host test`, UDC `fc000000.usb`, debugfs `mode=device`, `vbus5v0_typec` disabled (OP5 self-powered from 12 V and never sourcing VBUS). Two composite gadget runs were done:

1. `acm.0` + `ecm.0` (CDC ACM + CDC ECM).
2. `acm.0` + `rndis.0` (CDC ACM + RNDIS; ConfigFS rejected linking `rndis.0` while `ecm.0` was linked, so ECM was unlinked for this run).

N3 watcher (read-only; log only in `/data/local/tmp`, removed after pull) recorded the following state changes with **no sysfs writes** and with the About **OTG Mobile setting OFF**:

| Phase | `otg_state` / attach | UDC / xHCI | USB devices / drivers |
|---|---|---|---|
| Stock on PC | `3` peripheral, `as_ufp` | UDC configured; roots `usb1,usb2` | internal `2-1` `2ca3:1020` only |
| Cable unplugged | `1` idle, `not_attached` | UDC `not attached` | internal only |
| Connected to OP5 gadget | `9` host, `as_dfp` | UDC absent; `xhci-hcd.0.auto` roots `usb3,usb4` added | `3-1` `1d6b:0104` product `OP5 N3 USB host test`, 480 Mbps, `usb` |
| ACM+ECM window | `9` host | roots `usb1..usb4` | `3-1:1.0` `02/02/01 -> cdc_acm`; `1.1` `0a/00/00 -> cdc_acm`; `1.2` `02/06/00 -> cdc_ether`; `1.3` `0a/00/00 -> cdc_ether`; `/sys/class/tty/ttyACM0`; net `usb0`; `rndis_host`/`uvcvideo` unbound |
| ACM+RNDIS window | `9` host | roots `usb1..usb4` | `1.0/1.1 -> cdc_acm`; `1.2` `e0/01/03 -> rndis_host`; `1.3` `0a/00/00 -> rndis_host`; `ttyACM0`; net `usb0`; `cdc_ether` unbound |
| Cable back on PC | `1` idle → `3` peripheral, `as_ufp` | UDC reappears `configured`; roots return to `usb1,usb2` | internal `2-1` only; no reboot, same boot_id |

The internal radio `2-1` `2ca3:1020` stayed present throughout host windows; only the external `usb3`/`usb4` root hubs and `3-1` device appeared. `uvcvideo` stayed registered with no bound device; `cdc_eem`/`ncm`/`subset` were not exercised. The host window showed one transient re-enumeration (bindings briefly empty, then restored) while the cable/OP5 was handled; both OP5 and N3 logs show repeated `device reset`/re-CONFIGURED around that point. The final return to PC restored the original state without power-cycle or reboot.

OP5-side watcher during the ACM+RNDIS window: `vbus5v0_typec` regulator stayed `disabled`; `extcon0` changed from `USB=0,USB-HOST=0,USB_VBUS_EN=0,SDP=0` to `USB=1,USB-HOST=0,USB_VBUS_EN=0,SDP=1` during the connection; UDC `fc000000.usb` went `not attached` → `configured` → `not attached`; OP5's `data_role`/`power_role` stayed in the bracketed `[device]`/`[sink]` selection. This shows N3 presented a host/standard-downstream-port session and enumerated the OP5 gadget; OP5 never sourced VBUS. **Exact VBUS voltage/current was not measured** (no inline meter); 5 V/current-limit remains **UNVERIFIED/HYPOTHESIS**.

The automatic N3 host transition (`3 -> 9 -> 3` with no sysfs write or OTG Mobile toggle) is a **LIVE** observation; the exact trigger in `typec-dji-otg`/hardware CC logic is not identified statically (the deterministic manual path remains write `2` for host and `1` for peripheral).

## 4. Built-in driver status

| Driver / node | Config | Live Phase 4.3 status |
|---|---|---|
| `cdc_acm` | `CONFIG_USB_ACM=1` (built-in) | **LIVE** bound OP5 ACM interfaces `3-1:1.0`/`1.1`; `/sys/class/tty/ttyACM0` created. No data I/O exercised. |
| `cdc_ether` | `CONFIG_USB_NET_CDCETHER=1`, `CONFIG_USB_USBNET=1` | **LIVE** bound OP5 ECM interfaces `3-1:1.2`/`1.3`; host net `usb0` created. No DHCP/throughput test. |
| `rndis_host` | `CONFIG_USB_NET_RNDIS_HOST=1`, `CONFIG_USB_USBNET=1` | **LIVE** bound OP5 RNDIS interfaces `3-1:1.2`/`1.3`; host net `usb0` created. No DHCP/throughput test. |
| `uvcvideo` | `CONFIG_USB_VIDEO_CLASS=1` (built-in), `CONFIG_USB_VIDEO_CLASS_INPUT_EVDEV=1` | **LIVE registered** at `/sys/bus/usb/drivers/uvcvideo`; no UVC device bound. `/dev/video*` absent; `/sys/class/video4linux/video1..20` are N3 camera `vdev*` nodes. Active UVC test pattern/capture remains pending (OP5 has `CONFIG_USB_CONFIGFS_F_UVC=y` but no userspace `uvc-gadget`; N3 has no `v4l2-ctl`/`ffmpeg`). |
| `cdc_eem`, `cdc_ncm`, `cdc_subset`, `cdc_wdm`, `option`, `qmi_wwan`, `usbhid`, `usb-storage`, `usb`, `usbfs`, `hub` | built-in | Registered; only `usb`, `hub`, `usbfs` had baseline internal bindings; not tested with external devices. |
| Missing chip drivers (`r8152`, `ax88179`, `ftdi_sio`, `cp210x`, `pl2303`, `ch341`, `ats`, `rtl88xxau`) | absent from embedded configs | No device/test; no external module compiled in Phase 4.3. |

UVC-to-overlay/OMX display integration remains **HYPOTHESIS**; existing live external display path is still `pc-display` TCP 5572 over device-mode RNDIS.

## 5. Cleanup and final state

- **N3:** same boot_id (`1f995947…`), no reboot; `otg_state=3`/peripheral, UDC `configured`, `/vendor` `ro` from `mmcblk0p16` with 14 entries, `dmslice` absent, staged files absent, `crash_counter=0`, `wipe_counter=0`, `lk_log_num=0`, `kexec_loaded=0`/`kexec_crash_loaded=1`, Enforcing slot 2, TCP 4444 refused (host route re-added for the check); watcher script/log removed from `/data/local/tmp`.
- **OP5:** host DTB restored (`e5f17fdc…`), `armbianEnv.txt` unchanged, existing backups untouched, ConfigFS gadget removed, `/tmp` watcher/log removed, rebooted; `mode=host`, `/sys/class/udc` empty, `/sys/class/typec` empty, `vbus5v0_typec=disabled`, Wi-Fi/Tailscale online.
- **Test conditions:** no `/system`, `/vendor`, RPMB/OTP/efuse, module load, runtime permissive, USB debugfs register read/write or RF TX were exercised in this run; OP5 was self-powered with `vbus5v0_typec` disabled so no backfeed.

## 5a. Static follow-up (2026-12-25)

**STATIC** cross-build audit added no change to the live baseline: the same USB
class configs (built-in `uvcvideo`, `cdc_acm`, `usbnet`/`cdc_ether`/`rndis_host`/
EEM/NCM/subset/QMI_WWAN, `usb_serial`/`option`, ConfigFS UVC/UAC1/FS, DWC3
dual-role and `TYPEC_DJI_OTG`; absent chip drivers/`USB_MON`/module-signing)
hold in N3 `0900`/`1000`/`1100`/`1300` and G3 `1400`/`1600`. N3 and G3 DTs share
the external OTG `usb@f9100000` + internal host structure and lack a 5 V VBUS
regulator; G2 `01.12.0000` DT additionally has a `fusb302` I2C node with
`vbus5v` GPIO (static only; G2 AP config/host mode untested). O4/SDR 2
DT/config plaintext is absent locally. The exact next-stage hardware list is in
[USB host drivers and external modules](usb-host-driver-options.md#exact-host-side-bench-requirements-x5).

## 6. Remaining work

1. **UVC:** supply a UVC test-pattern source (or a minimal userspace UVC gadget/capture helper), verify `uvcvideo` binds and creates a `/dev/videoN` (exclude N3 camera `vdev*` nodes), capture bounded frames, and test an overlay/OMX presentation path separately from input cadence/latency.
2. **VBUS measurement:** repeat the N3↔OP5 host window with an inline USB-C meter (voltage/current) and record current limit; OP5 self-powered enumeration is established.
3. **Data paths:** bring up RNDIS/ECM on OP5/N3 and measure DHCP/throughput; exercise CDC-ACM data; compile missing-chip drivers only if a live device requires them; test Wi-Fi monitor-mode RX and TX paths separately.
4. **Phase 4.2 active items** (display plane push, input physical-button observation/frozen-UI combo, PWM channel, codec ioctl logger) remain separate active bench steps; full SD-OS blocker #4 hardware quiesce writes remain open.

## Related

- [USB host driver options](usb-host-driver-options.md)
- [OTG host and field control](../protocol/otg-host-and-field-control.md)
- [N3 display/VSync/input/PWM and codec ABI](../mods-and-ui/n3-display-vsync-input-dvr.md)
- [N3 SD-OS probe](../firmware/n3-sdos-probe.md)
