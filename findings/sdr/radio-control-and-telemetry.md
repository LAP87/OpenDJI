# Radio Control Surface, `dji_sdrs_agent`, WLM, Telemetry & GFSK (1403)

Covers the stock control plane surrounding Sparrow2 on N3/G3: `dji_sdrs_agent`, `hdvt_gnd`, `dji_wlm`, `/dev/ttyS1` runtime telemetry, `S2Whole` logs, and the GFSK `1403` module.

---

## 1. `dji_sdrs_agent` (`0x0e04` / wire `0x8e`) & `hdvt_gnd` (`0x0e00` / wire `0x0e`)

**Confirmed live & statically:**
- **DUML addressing:** Machine `0x0e` (`vt_gnd`) represents the Sparrow2 die and its AP proxies:
  - `0x0e00` (`packid 0x0e`): **`hdvt_gnd`** (the die itself). Replies `00/01` → `zv300_gls rc Ver`, `00/ff` → build `2025-04-15|21:28:56`.
  - `0x0e03` (`packid 0x6e`): **`dji_gfsk_agent`**.
  - `0x0e04` (`packid 0x8e`): **`dji_sdrs_agent`**. Directly addressable from PC on `0x8e` (`00/00` ping, `00/01` version, `00/ff` build, `06/79` 402 B fw table, `06/76` opts 0–2, and param-manager `set 0x03`/`0x01`).
  - `0x0e07` (`packid 0xee`): **`dji_wlm`** (Wireless Link Manager).
- **`dji_sdrs_agent` ownership:** Owns `/dev/ttyS1` @ 921600, `/dev/bulk_usb` (via `usbpri_host_*`), GPIO reset/power/FEM pins, and `bootctrl` (flashing the 12 images via `brload` + `fastboot`).
  - `sa_reset_pin_init` (`0x00132e70`) and `sa_reset_modem` (`0x00133240`, 11 ms pulse) reset the die on initial agent bringup, though `sa_bootctrl_task_entry` skips re-flashing an already-booted `2ca3:1020` die if `dji.sdrs_agent_service_startup=1`.
  - Has **no** IQ/FFT/spectrum commands.
- **PC → die relay chain:**
  `gadget /dev/usb-ffs/bulk` → `usbpri_slave_*` → `libduml_frwk` parser → `duss_mb_find_route_item` → `dji_sdrs_agent` (`0x0e04`) → `usbpri_host_send` → `/dev/bulk_usb` → die (`0x0e`).

---

## 2. Die `set 0x09` & Factory Console (`09/55`) Surface

Live probes on N3 (`fw 0900`) and G3 (`fw 1400`) via USB MI4 (`0x2a → 0x0e`) and `duss_event_shell` (`0/0x89` `msg_send` from `0x1c01`/`0x0e04`):

| Command | Behavior (Unlinked) | Behavior (O4 Linked) | Notes |
|---|---|---|---|
| `09/45` | `01 00 02 00 00 00 00 00 00 00` | `01 00 02 2a 03 00 00 00 00 00` | Radio/link status (`b3=0x2a` ch 42, `b4=0x03` 5.8G) |
| `09/a4` | `00 00` | `00 00` or `00 01` | Link/audience flag (`handleGndWatchModeConfig`) |
| `09/2c` | `"Sparrow"` (`f05`) / `1` (`f06`) | `"Sparrow"` (`f05`) / `1` (`f06`) | TM protocol (`54 4D 19 <field> 00 00 00 00`) |
| `09/55 0002` | `00 01 07` (`Search`) | Live CP state | Auto-test CP state (`00` Idle .. `0a` L1C_ERR) |
| `09/55 00640018 <cmd>` | Silent (`0x2a`) / `-1002` (`msg_send`) | Silent / `-1002` | Factory console gated inside the die beyond transport/source |
| `09/0d` | Silent | Ack `00` (UI-mode dependent on N3) | **Parallel surface:** acked by die, **ignored by stock UI** (`HdvtManager::modemSetChannel` via UI is authoritative) |
| `09/21`, `09/1b`, `09/40` | Silent from host | Silent from host | VT config, channel list (`65 B`), per-channel stats — internal MB only |
| `09/a5`, `09/a7` | Ack `00` | Ack `00` | Watch-mode scan/select; does not tune N3 channel |

- **G3 vs N3:** G3 (`fw 1400`) answers 11 IDs in empty `set 0x09` sweep (`00, 09, 0d, 15, 1a, 2f, 39, 5c, 27, 28, 45`), N3 answers 16 (`00, 09, 15, 1a, 27, 28, 2f, 45, 80, 94, a4, a5, a7, b8, ec, ee`). Both share identical `09/45`, `09/2c`, `09/0d` gating, and silent `09/55 00640018`.
- **Sender allowlist on die:** Only `0x0a` / `0x2a` from PC receive replies; `0x1c`/`0x2e`/`0x3c`/`0x6e`/`0xee` are ignored.

---

## 3. WLM (`dji_wlm`, `0x0e07` / `0xee`) — Why AP-Side Band Control Failed

- Ability negotiation (`0x5141`) logs named band fields (`freq_band_2_4G`, `freq_band_5_8G`, `freq_band_5_2G`, `freq_band_sub2g`, `freq_band_ham`, `band_width_0_5M..80M`) and confirmed `5.8G=1`, `5.2G=1`, `10/20M=1` with a linked drone.
- **No manual frequency control via WLM (negative finding 2026-12-01):** `manual_select_freq`/`manual_select_band` are read-only peer capability fields (zero setters in any binary). `wlm_lk_ctrl_set_sdr_param` (`0x20b200`) derives the band from Wi-Fi mode (`0x900ec`), not arbitrary MHz values.
- `wlm_test.cfg.json` property override does not enable `data_fwd`/`enable_dls` in `dji_wlm`.
- **Note on `wlm_ds_common_dump`:** The logged `freq` field is actually `recv_cnt`, and `bitrate` is `recv_bytes << 3` (log format bug in `0x19dbd0`).

---

## 4. Runtime Telemetry (`/dev/ttyS1` & `S2Whole`)

- **Runtime `/dev/ttyS1` (after AP boot):** One-way die → AP plain-text stream (`921600 8N1`), split by `<seconds.millis>` timestamps (`uart_log_store`). Carries `cp_role`/`cp state`/`sdr state`/`ssfn`, `<sdrap>[t=...]` (`ext_fc` pitch/roll/yaw, `temperature`, `link_state`), `[static][capture]` internal MB traffic, and `gfsk` stats. State transitions observed: `linked (7/6) -> transient (8/6) -> unlinked (2/4)`.
- **`S2Whole` (`iface 7`, `s2_da`):** Binary telemetry framed with magic `u16 0x64f6` + `0xB480` marker + opcode + `payload_len`. Contains 64 opcodes (~1.4M records/100 MB, e.g., `0x1020`, `0x103a`, `0x1005/07/09/0b` quad). **No raw I/Q or frequency field** (low entropy `0.5–2.1`; `{240, 480}` / `{512, 576, 640, 192}` correlate with link bandwidth).
- **`sdr_dump` (`iface 6`, `s2_sdrdump`):** Driven by `logsave_fastdump.c` / `fault_dump` (device-initiated crash dump with `` `~!@#$^&Dump Data: `` framing), explaining why blind host OUT writes time out (`ETIMEDOUT`).

---

## 5. GFSK Module `1403` (`ZV300_GFSK v48.00.07.47`)

Static RE of `zv300_1403_v48.00.07.47_20260113.pro.fw.sig` (`88,128 B`, IM\*H `PRAK` plaintext, XIP flat at `0x260`, SP `0x20006000`):
- **Capabilities:** SPI command counters (`ping`, `activate`, `upgrade`, `up41`, `up42`, `up4F`, `up81..85`), Direct Test Mode (`Enter DTM mode.`, `DTM Fix Freq:%d`), `AES-128/192/256-CCM` + `ECB` (S-box `@0x12a08`, T-tables `@0x12b08..0x13b08` mathematically verified), and `v1` framing (`APP_PAIR_STATE`, `APP_SLEEP_STATE`).
- **Refuted claims (adversarial review):**
  - The `"KEY:%02x...IV:%02x..."` string at `0x12828` is **dead data with zero xrefs** — it does not print cleartext keys.
  - Contains zero CVBS/FM/NTSC/PAL/IQ strings — `1403` is a 2.4 GHz GFSK link, not an analog video path. Its `APP_PAIR_STATE`/`APP_SLEEP_STATE` framing points at app pairing, **not** at the RC path (see §5.1).
- **Safety:** DTM / TX functions are never exercised (receive-only policy).

### 5.1 It keeps transmitting in analog mode

A user-supplied SpectrumV6 capture (centre 2440.808 MHz, span 244.8 MHz, 2.4 GHz
band) taken while the goggles were decoding analog shows two strong carriers at
about **2460 and 2472 MHz, −25 dBm**, plus a broad hump near 2415–2425 MHz. On
the same unit in that state:

- `settings get global wifi_on` and `bluetooth_on` return nothing, and no WiFi,
  Bluetooth, `wpa_supplicant`, `hostapd` or `dji_*` process exists — the whole
  user space is `init`, `logd`, `vold`, `netd`, five `usb_bulk_raw`, `adbd` and
  our daemon.
- So the emission is **not** Android WiFi/BT and not our SDR: it is the `1403`
  GFSK control link, which runs on its own MCU over SPI and is independent of
  the AP takeover and of the Android stack.

Two consequences worth keeping straight:

- **It is not the RC link.** With a normal analog setup the RC is a third-party
  transmitter (RadioMaster/ELRS and similar) talking directly to the aircraft's
  receiver; the goggles are not in that path at all. The earlier note in this
  section that called `1403` the "RC/telemetry path" was wrong. What the goggles
  emit on 2.4 GHz is their **own** link — most plausibly the app/pairing channel
  (`APP_PAIR_STATE`), or leftover HDVT/O4 link maintenance. Which of the two is
  not established.
- That makes it pure overhead in analog mode and a candidate to disable: it has
  `activate`/`APP_SLEEP_STATE` states, so a sleep command exists in principle.
  Nothing here was transmitted or changed.
- It remains a *candidate* owner of the **507 ms L1C2 slot cycle**
  (`analog-receive-cycle.md` §5), but a weaker one than stated before: a 50 ×
  10.13 ms schedule would explain the period, yet nothing ties that schedule to
  the 2.4 GHz MCU. Correlating 1403 SPI traffic with the slot counters would
  settle it.

Not established: whether any 2.4 GHz harmonic or intermodulation product lands in
the 5.8 GHz passband, whether the bursts perturb the analog AGC, and whether the
sleep state is reachable from the AP side without the stock agent.

### 5.2 Attempting to turn it off (2026-12-12, N3)

First, the Android side is ruled out completely: `/sys/class/net` contains only
`lo` and `rndis0`, there are no SDIO devices, no `/sys/class/ieee80211` and no
`/sys/class/bluetooth`. The SoC's WiFi/BT combo is not even enumerated, so the
emission cannot come from the Android stack.

The die reports the link as active before and after every attempt:

```
09/45 -> 01 00 02 00 00 00 00 00 00 00
```

Commands tried against the die (`0x0e`) and the goggles target (`0x1b`), each
followed by a fresh `09/45` read:

| Command | Payload | Reply | Link status after |
|---|---|---|---|
| `0x00/0x36` deactivate_device → `0x1b` | `01` | none | unchanged |
| `0x00/0x36` deactivate_device → `0x0e` | `01` | none | unchanged |
| `0x09/0x0d` channel select → `0x0e` | `0000` | none | unchanged |
| `0x09/0x0d` channel select → `0x0e` | `ffff` | none | unchanged |
| `0x00/0x8d` sleep negotiate → `0x0e` | `01` | none | unchanged |

**We could not turn it off from the exposed surface.** The die answers the
`09/45` query but ignores these writes, so the 2.4 GHz link is driven either by
a path we have not mapped (the die→`1403` SPI command set: `activate`,
`up41/42/4F`, `up81..85`) or by the stock UI. Nothing was transmitted, and the
goggles stayed reachable throughout.

**The decisive test is still RF, not software:** power the goggles off and
re-measure the same span. If the carriers at 2460/2472 MHz persist, they are not
the goggles at all but a nearby O4 air unit or RC — which would also explain the
−25 dBm level. Until that is done, "the goggles keep transmitting" is an
inference, not a measurement.

Why this matters for the analog stack and for Tinkerglass: if the link is the
goggles', it is a permanent battery and self-interference cost in a mode that
does not use it, and the only clean fix is a die-side command we have not found. The next cheap
test is to log the GFSK burst timing (or the 1403 SPI traffic) alongside the
analog stream and correlate it with the 507 ms cycle and with periodic artifacts.


### 5.3 The RF power pins are reachable from userspace

`etc/dji.json` gives `sdrs_agent_service.configuration`:

| Pin | Group/port/index | GPIO | Effect of writing 0 |
|---|---|---|---|
| `sys_power_pin` | 3/0/0 | **96** (`f8039000.gpio3`, already `out`, value 1) | the Sparrow2 AP disappears from USB (`2ca3:1020` gone); setting it back to 1 does **not** restore it — a full `s2_ap_bringup.py` is required |
| `fem_power_pin` | 3/0/3 | **99** (`out`, value 1 after export) | the AP survives; this is the safe lever for a front-end on/off test |

Both are reachable through `/sys/class/gpio`, so a test does not need the agent.
The map matches the G3 values in `sdrs-agent-surface.md` §1, so it is the same
configuration on N3.

**Not measured:** whether either pin changes the 2.4 GHz emission. That needs a
receiver at 2.4 GHz, which we do not have locally. The designed test is a blink:
toggle GPIO 99 every few seconds while an external analyzer watches the
2460/2472 MHz carriers. If they blink with the pin, the emission is the SDR
front end; if they do not, it is a clock/LO inside the AP or another device
entirely. `sys_power_pin` must not be used for this: it takes the AP down and
costs a bring-up each cycle.

### 5.4 Correction: the 2.4 GHz emitter is Pigeon, not Sparrow2

The radio board carries **two separate modules behind one USB hub**
(`sdrs-agent-surface.md` §3):

- **Sparrow (S1)** — the 5.8 GHz SDR, i.e. the `2ca3:1020` AP this project hooks.
- **Pigeon (P1)** — a second module that attaches over **USB CDC** (`/sys/class/tty/ttyACM%d`),
  with its own power, reset and shutdown calls in the agent
  (`sa_relay_shutdown_pigeon`, `sa_relay_reset_pigeon`, "request power off/reset/on
  modem", "hold/release modem") and a tie-in to WLM, the Wi-Fi Link Manager.

So the 2.4 GHz carriers are almost certainly **Pigeon**, not Sparrow2, and that is
consistent with the pin test in §5.3: cutting `sys_power_pin` (GPIO 96) removed
the AP from USB and left everything else alone. Sparrow2 is 5.8 GHz only.

The lever is therefore Pigeon's own power-off, which exists in the agent but has
no exposed CLI. Next step: find the relay/MB command id behind "request power off
modem" and send it to `0x0e04`, or drive the shared `reset_pin` (GPIO 0, `out`,
value 1, group 0/port 0/index 0). Both are untested; the reset pin probably takes
Sparrow2 down as well.

### 5.5 What actually turns Pigeon off

From the `zv300-0900` decompiled `dji_sdrs_agent`:

- `sa_power_off_modem()` drives **both** power pins low (`sys_power_pin` and
  `fem_power_pin`, via `sa_power_pin_ctrl`); `sa_power_on_modem()` is the inverse.
- `sa_hold_modem_reset()` drives the single `reset_pin` low ("hold P1/S1 reset
  pin"); `sa_release_modem_reset()` releases it.
- **The Pigeon-specific shutdown is not a pin.** `sa_relay_shutdown_pigeon()`,
  called from `sa_relay_try_open()` after `sa_relay_route_switch(param,1)`,
  sends a DUSS event through `duss_event_send_sync()` with command word
  `0x0000000b`, class word `0x00400904`, a rolling sequence number and two more
  fields (`2`, `0x0200`). `sa_relay_reset_pigeon()` uses `0x400907`;
  `sa_relay_get_profile()` uses `0x000900fb` with `0x400900`.
- The receiver is `sa_event_wlm_pwr_ctrl_set()` in `sa_event.c`: it reads a
  **power level byte** at `param_2 + 0x18` (0–6) and switches on a table; level
  `1` → `sa_power_on_modem()` + `sa_release_modem_reset()`, level `2` → power off.

Measured on N3 (`reset_pin` = GPIO 0): holding it low removes `2ca3:1020` from
USB and releasing it does **not** bring the AP back — the reset is shared with
Sparrow2, exactly as the "P1/S1" string says. There is no Pigeon-only GPIO; the
clean lever is the DUSS event.

Not yet established: the event id under which `sa_event_wlm_pwr_ctrl_set` is
registered (the handler table at `0x15aba0` reads zero in the file image and is
filled by relocation at load), and whether Pigeon's CDC channel is open while it
is transmitting.

### 5.6 The event id format, and the exact Pigeon frames

The DUSS event id is the DUML `(cmd_id, cmd_set)` pair packed little-endian as
32 bits: **low 16 = cmd_id, high 16 = cmd_set**. Confirmed from the senders:

| Sender | 32-bit id | DUML pair | DUML name |
|---|---|---|---|
| `dji_sys` `wa140_query_state_task` | `0x0006002F` | `0x06/0x2F` | `uav_rc_pair_frequency` |
| `sa_relay_get_profile` | `0x000900FB` | `0x09/0xFB` | — |
| `sa_relay_shutdown_pigeon` | `0x0000000B` | `0x00/0x0B` | `uav_general_set_reboot_device` |

So the relay's "shutdown Pigeon" is a **reboot-device** event, not a private
opcode. What scopes it to Pigeon is the second word, constant per call site:
`0x00400904` shutdown, `0x00400907` reset, `0x00400900` profile query. The rest
is a rolling sequence number and two arguments (`2`, `0x0200` for shutdown).

Tried from the PC and rejected: `0x07/0x05` (`uav_wifi_set_ap_power`) to `0x8e`
and `0x0e` returns `e0` and leaves `09/45` unchanged, so it is not the WLM
power-ctrl entry either.

Still missing: the meaning of the `0x0049xx` word and which service owns the
relay client handle. The candidates are narrow — the agent's event table
(`sa_event_wlm_pwr_ctrl_set`, power level at payload `+0x18`, 0–6) or Pigeon's
CDC channel. `duss_shell msg_send` can carry the pair, but the shell needs a
route pair that exists in the compiled MB table (`glass_service/gls_sdr`) first.
