# N3 USB-C OTG host bench (OP5 gadget, built-in drivers)

[Device guides](../README.md) · [N3 SD-OS bring-up gates](n3-sdos-bringup-gates.md) · [N3 USB host/OTG baseline](../../findings/digital-video/n3-usb-host-otg-baseline.md)

Use this procedure to verify the N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`) external USB-C port as a USB host with a self-powered Orange Pi 5 (OP5) acting as a USB gadget. The live 2026-12-22 run verified automatic N3 host-role entry, external xHCI enumeration, built-in `cdc_acm`/`cdc_ether`/`rndis_host` binding, and clean return to device mode without a reboot. UVC capture and voltage/current metering remain separate steps.

Safety gates:

- Use personally owned hardware; never write `/system`, `/vendor`, RPMB/OTP/efuse, and avoid block-device writes during the USB bench.
- Do not write `vbus_state`, `reset_state` or `cclogic_irq_state`; those are not role controls.
- The N3 auto-switched `otg_state` (`3 peripheral` → `9 host` → `3 peripheral`) when connected to a UFP gadget with the About **OTG Mobile** setting OFF. No sysfs write was needed. If a manual fallback is required, write `2` for host and `1` for peripheral (never write back the read value `3`); never let `keep_awake.sh` run during the window.
- OP5 must be self-powered and must not source VBUS: check `vbus5v0_typec` is `disabled` and USB-C is in device/gadget mode before attaching N3.
- Keep the cable-swap window short (20–30 s). ADB/RNDIS/DUML on N3 drop while N3 is host; a bounded on-device watcher logs `/sys` and restores nothing because it performs no writes. A power-cycle is the fallback recovery.
- Do not use a PC USB-C port or another host as the peripheral; host-to-host connection does not enumerate and risks VBUS contention. Passive USB-A hubs need a USB-C OTG adapter and cannot power downstream devices.

## 1. Read-only baseline (N3 on PC, root ADB)

```sh
python3 tools/field/n3_usb_census.py --live --pretty
```

Expect N3 `ro.product.device=e3t_zv300`, build `29024`, Enforcing slot 2, `otg_state=3`/`otg_state_str=peripheral`/`attach_state=as_ufp`, UDC `f9100000.usb` `configured`, platform drivers `dwc3`/`typec-dji-otg`/`xhci-hcd`, internal `2-1` `2ca3:1020`, `/sys/bus/usb/drivers/{cdc_acm,cdc_ether,rndis_host,uvcvideo}` registered, `/sys/class/video4linux/video1..20` named `vdev*`, and no `/dev/video*` UVC node. Confirm `/vendor` is `ro` and no `n3_selinux` carrier or TCP 4444 shell is active.

## 2. Prepare OP5 as a gadget (SSH, self-powered)

The OP5's active `rk3588s-orangepi-5.dtb` may have `dr_mode=host` (check with `fdtget`). Its existing backup `rk3588s-orangepi-5.dtb.bak-20261209` has `dr_mode=otg`. Temporarily copy the backup over the active DTB, reboot OP5, and remember to restore the host DTB after the test:

```sh
# On OP5 (root SSH)
cd /boot/dtb/rockchip
cp -n rk3588s-orangepi-5.dtb rk3588s-orangepi-5.dtb.host-phase43
cp rk3588s-orangepi-5.dtb.bak-20261209 rk3588s-orangepi-5.dtb
sync && reboot
```

After OP5 reconnects, put the USB-C controller in device mode and create a temporary ConfigFS gadget (RAM only). `vbus5v0_typec` must remain `disabled`:

```sh
# On OP5 after reboot
echo device > /sys/kernel/debug/usb/fc000000.usb/mode

G=/sys/kernel/config/usb_gadget/odji_phase43
mkdir -p "$G/strings/0x409" "$G/configs/c.1/strings/0x409" \
  "$G/functions/acm.0" "$G/functions/rndis.0"
echo 0x1d6b > "$G/idVendor"; echo 0x0104 > "$G/idProduct"
echo 0x0200 > "$G/bcdUSB"; echo 0x0100 > "$G/bcdDevice"
echo OpenDJI > "$G/strings/0x409/manufacturer"
echo "OP5 N3 USB host test" > "$G/strings/0x409/product"
echo ODJI-PHASE43 > "$G/strings/0x409/serialnumber"
echo "CDC ACM + RNDIS" > "$G/configs/c.1/strings/0x409/configuration"
echo 250 > "$G/configs/c.1/MaxPower"
echo 02:43:50:00:00:02 > "$G/functions/rndis.0/dev_addr"
ln -s "$G/functions/acm.0" "$G/configs/c.1/acm.0"
ln -s "$G/functions/rndis.0" "$G/configs/c.1/rndis.0"
printf fc000000.usb > "$G/UDC"
cat /sys/class/udc/fc000000.usb/state      # not attached before N3 attaches
```

For the ECM variant, create `functions/ecm.0` and link it instead of `rndis.0`; ConfigFS rejected linking `rndis.0` and `ecm.0` simultaneously in this run.

## 3. Bounded N3 watcher and cable swap

Before swapping the cable, start a bounded read-only watcher on N3 that waits for the unplug transition and logs every second for up to 120 s. It must log only to a small temporary file (the 2026-12-22 run used `/data/local/tmp/phase43_host_watch.log` and was deleted after pulling) and perform no sysfs writes. Reproduce it as a small POSIX shell loop that records the fields listed in the [Phase 4.3 finding](../../findings/digital-video/n3-usb-host-otg-baseline.md):

- `otg_state`, `otg_state_str`, `attach_state`, `vbus_state` (read-only);
- UDC state, `xhci-hcd.0.auto` binding and root hubs;
- `/sys/bus/usb/devices` VID:PID/product/speed/driver;
- `cdc_acm`/`cdc_ether`/`rndis_host`/`uvcvideo` bindings, `ttyACM*`, net interfaces.

Then, with an operator present:

1. Unplug N3 USB-C from the PC and plug it into the OP5 USB-C port using a data-capable C-to-C cable.
2. Wait 20–30 s. On N3 expect `otg_state=9 (host)`, `attach_state=as_dfp`, `xhci-hcd.0.auto` roots `usb3`/`usb4`, and `3-1` `1d6b:0104` high-speed with `cdc_acm` on `1.0/1.1`, `rndis_host` (or `cdc_ether`) on `1.2/1.3`, `ttyACM0`, and `usb0`.
3. Unplug N3 from OP5 and reconnect it to the PC. Expect `otg_state=1 (idle)` then `3 (peripheral)`, UDC `configured`, and ADB to return; no reboot is typically needed.
4. If ADB does not return, power-cycle N3 and reconnect to the PC, then follow the [N3 SD-OS bring-up gates](n3-sdos-bringup-gates.md) recovery/verification steps (`crash_counter=0`, vendor `ro`, TCP 4444 closed).

Expected OP5 side during the swap: `UDC fc000000.usb` goes `not attached` → `configured` (or `default`) → `not attached`, and `extcon0` shows `USB=1, USB-HOST=0, USB_VBUS_EN=0, SDP=1` while `vbus5v0_typec` remains `disabled`. This proves host data/role and VBUS session detection, not exact 5 V/current (use an inline USB meter for that).

## 4. Cleanup and OP5 restore

```sh
# On N3 (after pulling and deleting the temporary watcher/log and script)
adb shell 'rm -f /data/local/tmp/phase43_host_watch.log /data/local/tmp/phase43_n3_host_watch.sh'

# On OP5: stop watchers, remove gadget, restore the host DTB, reboot
G=/sys/kernel/config/usb_gadget/odji_phase43
printf '' > "$G/UDC"
rm -f "$G"/configs/c.1/{acm,ecm,rndis}.0
rmdir "$G"/configs/c.1/strings/0x409 "$G"/configs/c.1/strings "$G"/configs/c.1 \
  "$G"/configs "$G"/functions/{acm,ecm,rndis}.0 "$G"/functions \
  "$G"/strings/0x409 "$G"/strings "$G" 2>/dev/null || true
cd /boot/dtb/rockchip
cp rk3588s-orangepi-5.dtb.host-phase43 rk3588s-orangepi-5.dtb
sync && rm -f rk3588s-orangepi-5.dtb.host-phase43
reboot
```

After OP5 reboots verify `fdtget rk3588s-orangepi-5.dtb /usbdrd3_0/usb@fc000000 dr_mode` = `host`, `/sys/kernel/debug/usb/fc000000.usb/mode` = `host`, `/sys/class/udc` empty, no `usb_gadget` left, and `vbus5v0_typec` `disabled`. On N3 re-run the census and confirm stock Enforcing slot 2, `otg_state=3`, `/vendor` `ro` (14 entries), `crash_counter=0`, no temp files, and TCP 4444 refused.

## 5. Still open

Hardware to add for the next bench stage (details in [USB host driver options](../../findings/digital-video/usb-host-driver-options.md#exact-host-side-bench-requirements-x5)): an inline USB-C power/current meter, a self-powered UVC test-pattern source, a bounded userspace V4L2 capture helper, and optionally USB-Ethernet/serial/Wi-Fi dongles matching the absent chip drivers. Keep the meter on the N3 side, never backfeed VBUS from the OP5, and never probe G3 controller debugfs registers while clocks are gated.

- UVC active test: needs a UVC test-pattern source or userspace UVC gadget/capture helper; `uvcvideo` is registered but unbound in this run and `video1..20` are N3 camera `vdev*` nodes.
- Inline VBUS voltage/current measurement and current-limit check.
- RNDIS/ECM data path throughput/DHCP, CDC-ACM data I/O, missing-chip drivers (`r8152`, `ax88179`, `ftdi_sio`, `cp210x`, `pl2303`, `ch341`) only if a required device fails.
- Full N3 SD-OS blocker #4 hardware quiesce writes and the Phase 4.2 active display/input/DVR bench items remain pending.
