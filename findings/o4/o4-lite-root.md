# O4 Lite / O4 Air Unit Root (`dji_blackbox` RCE)

Root shell on the **O4 Lite / O4 Air Unit** (`za530`) through the same `dji_blackbox`
command injection used on the Goggles N3 (`zv300`). Only the DUML destination byte changes.

Source: `He-no3opbc9l/dji-o4-root` (2026-12-03). Third-party live result; the handler,
payload layout and reply codes are byte-consistent with our own N3 measurements in
[`../root-and-security/n3-root-and-persistence.md`](../root-and-security/n3-root-and-persistence.md).
Nothing here has been run on our bench yet — our own plan is
[`../root-and-security/o4-airunit-attack-plan.md`](../root-and-security/o4-airunit-attack-plan.md).

---

## 1. Identity

| Retail | Internal | Firmware covered | Notes |
|---|---|---|---|
| DJI O4 Air Unit / "O4 Lite" | `za530` | `v01.00.0100` … `v01.00.0400` | one firmware covers the SKU family |
| DJI O4 Air Unit Pro | `za5305` (`za530_pro`) | not in this source | see the attack plan for module `0802` naming |

The `za530` ↔ retail-name mapping is still ⚠️ single-source (same caveat as the attack plan
§1). Confirm from the unit's own identity XML before trusting it.

## 2. Vulnerability

`bb_event_cb_log_export_ext` builds a shell string with the caller's path and runs it
through `system()`:

```c
snprintf(buf, 0x200, "busybox df | grep %s", attacker_string);
system(buf);
```

No quoting, no metacharacter filter. A `;` in the path string is enough. The handler runs
as `uid 0` in `u:r:dji_services:s0`, which may execute `/system/bin/sh`.

| Property | Value |
|---|---|
| Handler | `bb_event_cb_log_export_ext` |
| DUML destination | `0x1D` (goggles use `0x5D`) |
| `cmd_set` / `cmd_id` | `0x19` / `0x31` |
| Result | root shell, `u:r:dji_services:s0` |
| Precondition | exporter idle, otherwise reply `0xD7` |

## 3. Wire format

```text
dst=0x1D  cmd_set=0x19  cmd_id=0x31
payload: 01 02 00 <len> <shell_string> 00
```

| Payload byte | Meaning |
|---|---|
| `0x01` | start marker |
| `0x02` | protocol v2 |
| `0x00` | reserved |
| `<len>` | length of the shell string |
| `<shell_string>` | NUL-terminated; `;` starts the injected command |

### DUML frame layout

Same v1 frame as the goggles, restated here because the destination byte is the only delta:

```text
byte 0        SOF = 0x55
byte 1-2      length, 10-bit LE; upper bits carry the version nibble
byte 3        CRC-8 over bytes 0..2 (reflected poly 0x8C, init 0x77)
byte 4        SRC (sender pack-id, e.g. 0x0A)
byte 5        DST (0x1D for za530, 0x5D for goggles)
byte 6-7      seq, 16-bit LE
byte 8        flags (0x40 = request, needs ack)
byte 9        cmd_set
byte 10       cmd_id
byte 11..N-3  payload
byte N-2..N-1 CRC-16 over the whole frame
```

CRC parameters are DJI's standard pair: CRC-8 **reflected poly `0x8C`, init `0x77`**;
CRC-16 seed `0x3692`, poly `0x8408`.

> **Porting warning.** The published tree states CRC-8 as "poly `0x31`, init `0xEE`" and
> ships a table that computes `0xA6` over the header `55 0d 04`. A real DJI header with
> those three bytes carries `0x33` (verified on the N3 broadcast frame), which is exactly
> what `0x8C`/`0x77` produces. The tree's CRC-16 table is correct. Either the air unit does
> not validate CRC-8, or the published tool works only because of that — use our
> `tools/duml` CRC-8, not the published table.

### Reply codes

| Byte | Meaning |
|---|---|
| `0x00` | command ran, exit status 0 |
| `0xE8` | shell ran but `df \| grep` matched nothing |
| `0xD7` | exporter busy — retry later |
| `0xE0` | no handler at (`cmd_set`, `cmd_id`) |

`0xE8` is the useful "handler alive" signal; `0xE0` means the handler moved or was removed
on that build.

## 4. Firmware / root matrix

| Firmware | Root | ADB | Anti-rollback | SELinux permissive |
|---|---|---|---|---|
| `v01.00.0100` | yes | yes | no | n/a |
| `v01.00.0200` | yes | yes | no | n/a |
| `v01.00.0300` | yes | yes | no | yes |
| `v01.00.0400` | yes | yes | **yes (1)** | yes |

- `v01.00.0200` has a Linux USB-autosuspend instability; the host script disables
  autosuspend for the `2ca3` device automatically.
- `v01.00.0400` sets `antirollback:1`. Once installed, the unit refuses to flash any older
  firmware — treat it as a one-way door.
- Anything newer than `0400` is unmapped. The N3 gained a metacharacter whitelist in
  `fw 1000`; assume the same hardening may appear on the air side without warning.

## 5. ADB activation

`adbd` ships on the unit but is not started, and when started from the stock trigger it can
abort because port `5037` is already held by an on-device `adb` client. The working
sequence, run from the root shell:

```sh
setprop service.adb.root 1
setprop service.adb.tcp.port 5555
/system/bin/adb kill-server
# kill leftover `adb` processes, then:
setprop sys.usb.config none
setprop sys.usb.config rndis,mass_storage,bulk,acm,adb
```

Success is `init.svc.adbd=running`, `sys.usb.state=rndis,mass_storage,bulk,acm,adb`, and
`/dev/usb-ffs/adb/ep2` present. On failure the script reverts to the no-ADB composition
`rndis,mass_storage,bulk,acm`.

Why this matters: `adbd` installs its smartsocket on `5037` and aborts if the port is taken.
The stock init trigger does not kill the on-device client, so the composite hangs instead of
assembling.

## 6. SELinux permissive flip

One byte in `/dev/mem` switches the kernel to permissive at runtime:

| Item | Value |
|---|---|
| Physical address | `0x011c5998` |
| Kernel | `5.4.123-rt59` (shared by `v0300` / `v0400`) |
| Persistence | none — reboot restores enforcing |
| Scope | tested on `v0300` / `v0400`; other builds untested |

The address is build-specific. Re-derive it before using it on another firmware, and do not
write it on a unit you have not snapshotted.

## 7. Host tooling in the reference tree

| File | Role |
|---|---|
| `root_and_adb.py` | end-to-end: finds the USB device, disables autosuspend, fixes the RNDIS address (`192.168.42.1/24`, device `.2`), runs the DUML shell, then activates ADB |
| `spawn_o4.py` | frame builder / sender for `dst=0x1D`, `19/31` |
| `crc_tables.py` | CRC-8/CRC-16 tables for the frame |
| `usb_adb.sh` | on-device USB composition switch with wait and revert |
| `selinux_permissive.c` / `.sh` | `/dev/mem` byte flip, build + push + run |
| `selinux_permissive` | prebuilt aarch64 binary (do not trust a binary you did not build) |

Transport: USB interface 4 (vendor bulk), endpoints `0x04` OUT / `0x85` IN, device `2ca3:0020`.
This is the same DUML pipe as the goggles' PC mode, so `tools/duml` works unchanged apart
from `--dst 0x1D`.

## 8. Open questions

- Does `za5305` (Pro) use the same `0x1D` destination? The attack plan assumes yes; unproven.
- Does `v01.00.0500+` carry the N3-style path whitelist?
- Is the SELinux byte at `0x011c5998` stable across `0100`/`0200`?
- Can the root shell reach the radio die (`2ca3:1020`) and the 60/80 MHz `bw_code` entries
  the goggles' L1C table lacks?
