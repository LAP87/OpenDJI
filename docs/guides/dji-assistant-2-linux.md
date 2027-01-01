# DJI Assistant 2 on Linux (Wine + a user-mode USB bridge)

How to run the official DJI Assistant 2 updater on Linux under Wine, and why it works.
Observed on a DJI Goggles N3 across firmware builds `01.00.0900`, `1000`, `1100`, `1300`
and `1500` (`1500` is a live observation, newer than the repository's
[firmware matrix](../../findings/firmware/zv300-firmware-matrix.md)); the USB-stack analysis
generalises to other DJI Assistant 2 targets, but the flash path below was confirmed only on
that unit.

This is interoperability documentation, not affiliated with or endorsed by DJI. It
includes no DJI software, firmware or data: the findings come from inspecting a
self-downloaded installer and observing one unit's USB traffic. A reference
implementation of the bridge (shim source, daemon and setup scripts) lives in a separate
open-source repository, linked at the end.

## 1. Why it is possible: the USB stack is user-mode libusb

Inspecting the installer (Inno Setup; the app is Qt5 with an embedded Chromium/CEF UI and
an `app.asar`) shows the engine reaches USB through **user-mode libusb**, not a
proprietary kernel-IOCTL driver:

- It ships `libusb0.dll`, `libusb0_dji.dll` and `libusb-1.0.dll`.
- `DJIService.exe` imports `libusb0_dji.dll` directly — a modified **libusb-win32** build.
  It uses only about 16 `usb_*` entry points (`usb_init`, `usb_open`, `usb_close`,
  `usb_bulk_read`, `usb_bulk_setup_async`/`usb_submit_async`/`usb_reap_async`, and so on).
- The bundled kernel drivers (`libusb0_dji.sys`, `libusb0_device.sys`) are the
  libusb-win32 family, installed by a `DriverSetup*.bat`. On Windows the device binds a
  libusb-win32 bulk driver and the app talks to it entirely from user space.

A user-mode USB client can be bridged to Linux's own libusb with no Windows kernel driver
at runtime, which is what makes the Linux path viable.

## 2. Why a plain Wine install is not enough

Installed into a Wine prefix, the engine finds no device:

- DJI's `libusb0_device.sys` does not load under Wine; `winedevice.exe` aborts on an
  unimplemented `ntoskrnl` entry point.
- Wine's own `wineusb.sys` plus `libusb-1.0` do load, but expose the **WinUSB** API,
  whereas DJI's user-mode `libusb0.dll`/`libusb0_dji.dll` expect the libusb-win32
  `\\.\libusb0-*` device interface (SetupAPI, `CreateFile`, `DeviceIoControl`).

There is no in-app fallback to libusb-1.0, so the kernel-driver route is a dead end.

## 3. The bridge: replace `libusb0_dji.dll` with a shim to a native daemon

```
DJIService.exe → libusb0_dji.dll (shim, 32-bit PE) → 127.0.0.1:47320 → djibridged (Linux) → libusb-1.0 → goggles
```

- A native Linux daemon opens the goggles (`2ca3:0020`) through system libusb-1.0 and
  exposes a small request/reply protocol on localhost.
- A 32-bit shim `libusb0_dji.dll` (built with MinGW-w64) is dropped into the app's engine
  folder in place of DJI's, with the original kept as a backup. It implements the
  libusb-win32 `usb_*` ABI and forwards each call over the socket.

## 4. ABI details the shim must match

The app reads these structures' fields directly, so layouts must match DJI's build, which
differs from stock libusb-win32:

- The device-path buffer is **1024 bytes** (stock libusb-win32 uses 512); the handle
  struct is `0x21c` bytes.
- `usb_bus`, `usb_device`, config, interface and endpoint descriptors are **packed**.
- Each DUML interface appears as its own `usb_device`. The device exposes several vendor
  bulk interfaces (`MI_03`–`MI_07`); the app matches
  `config->interface[0].altsetting[0].bInterfaceNumber == 4`, so the daemon lists one
  logical device per DUML interface and uses interface 4 (IN `0x85`, OUT `0x04`).
- The write path submits each packet once, then calls `usb_reap_async` with a 150 ms
  timeout up to five times and cancels on the first timeout. DJI's own DLL behaves the
  same way, so the shim should drop a slow write where Windows would; the app's
  higher-level retry repeats an unanswered command about every 160 ms.

## 5. The RNDIS network interface

When connected the goggles also present an RNDIS network interface and run an FTP server
at **192.168.60.2** with no DHCP server, so the host must assign itself
**192.168.60.1/24**. Two udev rules cover this: one marks the interface unmanaged so
NetworkManager does not tear it down attempting DHCP, the other assigns the static
address on connect. On the N3 this link is not used for flashing (see below), but it is
set up for completeness and for paths that do use it, such as log export on some models.

## 6. How a firmware flash travels (Goggles N3)

On the N3, upgraded through every step `01.00.0900` → `1000` → `1100` → `1300` → `1500`:

- The package is **not** pushed over FTP/RNDIS, despite strings that suggest it. Its three
  files go through the bridge as **DUML FileTrans, command set `0x00`, command id `0x2a`**, in
  chunks of 980 bytes: about 227,000 for `0900` and 247,000 for `1500`. The update service is
  entered with `0x83` and `0x84` and started with `0x85`; the goggles then report their
  progress with `0x42`. Sizes, counts and timing are in the
  [measurement note](../../findings/protocol/n3-assistant-update-flow.md).
- The flow does not use the upgrade control commands (set 0, `0x07`–`0x0b`), so no gate for
  them is needed on this unit. A bridge that has one must not search the firmware data for
  them: random bytes can look like such a command, which dropped one write in a measured
  update. The goggles asked for the missing chunks again and the update succeeded. The
  reference bridge had this fault until 2027-01-01; its
  [changelog](https://github.com/zoladkow/dji-linux-assistant/blob/main/CHANGELOG.md) says how
  to update an older copy. Other products may differ.
- **A/B slots** make the operation safe on this unit: the update writes the inactive slot,
  reboots into it near the mid-point, verifies, and reports complete (jumping to 100 %
  after the reboot). An interrupted or failed upload leaves the running slot intact; the
  risk window is the slot switch and first boot.

## 7. Known limitation: window repainting

The app often does not present new content until the pointer moves over the window, the
window is resized, or it loses or regains focus — lists stay on "loading", a confirmation
dialog appears only on resize. The content is drawn; Wine is not re-presenting its buffer
to the Wayland compositor until an input or resize event. It affects native dialogs too,
so it is a Wine/XWayland presentation issue rather than an app setting. On the test build,
`--disable-gpu`, CEF frame-scheduling and occlusion flags, and a Wine virtual desktop did
not resolve it. Workaround: nudge the pointer or resize the window. Candidate fixes to try:
Wine's native Wayland driver on a newer runner, a different compositor, or a Wine build
with XWayland damage-tracking patches.

## 8. Reference setup

Confirmed on Fedora Atomic (Bazzite) with Bottles as a flatpak, a win64 "application"
bottle on a Proton/Wine-GE-class runner, DXVK enabled, an Intel Xe GPU and a Wayland
desktop (the app running through XWayland). The Windows counterpart to this setup is in
the [Windows field notes](windows-field-notes.md).

A reference implementation — the shim source, the `djibridged` daemon, the udev rules and
setup/run scripts — is maintained separately at
[`zoladkow/dji-linux-assistant`](https://github.com/zoladkow/dji-linux-assistant). You
supply the DJI Assistant 2 installer yourself.
