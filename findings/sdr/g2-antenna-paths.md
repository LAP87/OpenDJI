# G2 Pigeon receive antenna paths and RXDFE map

**Device/build:** Goggles 2 (`e3t_zv900`, `10.00.81.98`, firmware `01.15.0000`,
Android incremental `39158`), Pigeon radio `2ca3:5002` with `za530` CP/X164
layout; compared with the `10.00.81.84` `wm169` layout.

**Evidence:** `STATIC` from decrypted `cp_RTOS.bin` / `cp_X164.bin` / X450 /
X451; `LIVE` from read-only ADB, Pigeon shell/PEEK32 and one controlled
receive-only CP configuration test; `HOST` from OpenDJI/tool checks; `EXTERNAL`
where third-party claims are noted. No RF transmit, firmware/partition,
`/system`, `/vendor` or `/cali` write was performed.

**Static inputs:** `za530` `cp_RTOS.bin` SHA-256
`d0af8ce845ad9761ef5654957532026e471b66a5c4905f5c3ddbd1c1c1daf51b`,
`cp_X164.bin` SHA-256
`cc95d2969dffae0912ee1b23213463e69e1c86a953ce3be173092ee22ce603e7`;
`wm169` comparison `cp_RTOS.bin`
`e2d7f538d639a2a667f490616d52036946791af5c778d174137a93109864223c`,
`cp_X164.bin`
`b08e0adb0824a6b7a2529d589b741013ebe41305cbb26d6b61d368e2659dd628`.
Related local records: [G2 Pigeon analog RX and display](g2-pigeon-analog-rx-and-display.md),
[za530 CP layout](g2-za530-cp-layout.md), [za530 X164 map](g2-za530-x164.md),
[Pigeon architecture](pigeon-zv900-architecture.md), and the
[G2 analog guide](../../docs/guides/g2-analog.md).

## What is proven

- **Shared X164 RX buffer table (`STATIC` + `LIVE` read-only).** All three
  Pigeon DSP images contain the same four-slot RX buffer pointer table:
  - X164 `za530` `0xBFE8..0xBFF4` and `wm169` `0xC050..0xC05C`
    = `[0xFAD40000, 0xFAD40000, 0xFAD9A000, 0xFADF4000]`;
  - X450 `za530` `0x278E0..0x278EC` and X451 `0x2675C..0x26768` match.
  - The four logical slots map to **three distinct SRAM rings** of
    `0x5A000` bytes each: ring 0 `0xFAD40000`, ring 1 `0xFAD9A000`
    (`+0x5A000`), ring 2 `0xFADF4000` (`+0x5A000`). Slot 0 and slot 1 both
    point to ring 0 (an alias).
  - Read-only Pigeon DTCM alias `0xF800BFE8` returned the same four words,
    and all three distinct rings showed changing words during stock SEARCH.
    At least three independent receive DMA paths are therefore real; there
    is no local proof of a fourth independent ring or fourth physical antenna.
- **No software antenna switch/LNA GPIO (`STATIC` + `LIVE`).** No
  antenna/RF-switch nodes were found in the Pigeon DTB, and no
  `/system/bin/antenna_switch.sh` exists on the Pigeon root. Strings in
  `dji_hdvt_gnd` mentioning that script are legacy/shared code (unproven
  external path). RF LNA/TIA/PGA gain is configured through RFIC/SPI, not a
  proven external GPIO switch.
- **RFIC/SPI four-column table (`STATIC`).** X164 data contains a four-column
  RFIC SPI register-address LUT at `za530` `0x11609834` (`wm169`
  `0x116097D4`), with four boundary/gain entries (`0x35/0x1D/0x25/0x2D` at
  `0x1160986C`; code refs `0x11409D6C`, `0x1140A5FE`, `0x1140C278`,
  `0x1140A592`, `0x1140B15C`, `0x1140C232`). This implies four RFIC register
  columns, but does not prove four active G2 RXDFE rings or four physical
  antennas.
- **G2 is not G3/N3 (`STATIC`).** G3/N3 Sparrow2 exposes four AP-visible
  `RXDFE0..3` chains (`0x71203634` G3, `0x71202E64` N3; 4-bit mask at bits
  16..19); G2 Pigeon uses CP RTOS and X164/X450/X451 DSPs with shared SRAM
  rings and no AP RF bus. Sparrow2 antenna masks and MRC controls cannot be
  copied to G2.
- **CP receive configuration path (`STATIC`).** Target `za530` CP RTOS
  (`base 0x10020000`): SDR dispatcher `0x101ABBE4`; `set=3,id=0x12` branch
  `0x101ABEB8`; wrapper `0x101AB4EC`; RX handler `0x10198024`; 13-byte RX
  parser `0x101977F0`; RX context getter `0x101E61D4`, context
  `0x110F3F8C`; CP→X164 type-`0x1d` sender `0x101A6FFC`; `set=3,id=0x2e`
  (`SET_ANALOG_MODE`) is a log-only stub `0x101AC1F4`. `wm169` equivalents:
  dispatcher `0x101A0978`, id-`0x12` wrapper `0x101A02D0`, handler
  `0x1018DE94`, parser `0x1018D9DC`, sender `0x1019C2F8`, id-`0x2e` stub
  `0x101A0F24`, context `0x110772D4`.
  - Parser fields (13-byte payload): `p[0]>>4` -> `RXctx+0x2C` (u16);
    `p[1]&0x0f` mode (`2` RX-only auto-AGC, `3` RX-only manual gain; modes
    `0`/`1` are TX-capable and must not be used); `p[2]`, `p[4]`, `p[9]`
    are parsed only in the general/TX-capable path and **skipped in RX-only
    modes 2/3, so `p[9]` cannot unlock RX paths**; `p[5..6]` signed s16 gain
    (stored to `RXctx+0x0C/+0x0E` in mode 3; mode 2 ignores payload gain and
    uses `-0x1d`); `p[7..8]` u16 NF (`0x03E9..0x043B` or `0x0824..0x0AB2`)
    at `RXctx+0x10`; `p[10]` bandwidth at `RXctx+0x12` in modes 2/3 while
    common `RXctx+0x06` is forced to `0x7FFF` (TX antenna bitmap forced off);
    `p[11]` 4-bit RXDFE/antenna mask (`<=0x0F`) stored at `RXctx+0x14` in
    modes 2/3 (general path stores at `RXctx+0x0A`); `p[12]` u8 `<=3` stored
    at `RXctx+0x2E` (meaning not established); modes 2/3 set `RXctx+0x00=1`.
  - `0xFEEDFACE` frame for `set=3,id=0x12`: header `(3<<14)|(1+13) = 0xC00E`
    -> `CE FA ED FE 0E C0 12`, then the 13 payload bytes. The bench mode-3
    candidate payload used gain `-30` (`E2 FF`), NF `0x09A8`, `bw=4`,
    `p[11]=0x0F`, `p[9]=0`, `p[12]=0`:
    `00 03 00 00 00 E2 FF A8 09 00 04 0F 00`.
- **X164 side anchors and limits (`STATIC`).** Type-`0x1d` dispatch table
  `za530` `0x116D7A24` (handler `0x114212FE`; `wm169` `0x116D7D64`,
  `0x114200A2`) receives a 48-byte RX context copy. X164 carries named
  `u16_rxdfe_bmp`, `DjiL1cRxdfeSchedule`, `u16_rx_ant_num`, `u16_rx_chain_num`
  and DFE/antenna validation strings (e.g. `0x116D645C`/`0x1C510`,
  `0x116D6428`/`0x1C4F8`, `0x116D6840`/`0x1145150C`/`0x11451828`,
  `0x116D48A4..0x1140A530`). The handler/scheduler body could not be fully
  decompiled because no CEVA-X1643 Ghidra SLEIGH processor/complete decoder is
  available; 16-bit X1622 oracles cover only a small fraction of X1643 cells.
  Therefore bit-to-ring mapping, any clamping by `u16_rx_ant_num` /
  `RX_DFE_MAX_PATH_NUM`, `p[12]`/`p[0]>>4` meaning and fourth-chain existence
  remain **UNPROVEN**.
- **Tooling state.** `pigeon_iq_tx` supports chain0 (`0xFAD40000`) and chain1
  (`0xFAD9A000`) via `ch0|ch1`; it does not expose chain2 (`0xFADF4000`).
  The untracked `pigeon_analog_dma.ko` maps chain0/chain1
  (`0xFAD40000..0xFADF4000`, chain2 base not streamed). There is no local G2
  antenna/MRC implementation or test; the external HaloOS G2 Analog guide
  claims native four-antenna MRC/30.72 MSPS dual streams, but remains
  unverified locally.

## Live one-shot receive-only configuration (`LIVE`, 2027-01-01)

The bench G2 was already running the clean-hook volatile CP image
(`3d814057…`) in SEARCH, with the analog stream stopped cleanly at
`/tmp/pigeon_iq_tx` and `dji_hdvt_gnd` stopped; `/dev/dmi_msg_local_cmd` was
free. A single mode-3 `set=3,id=0x12` frame with `p[11]=0x0F` was sent using
`pigeon_dmi_cmd` on Pigeon:

```text
TX (20 B): cefaedfe0ec0120003000000e2ffa80900040f00
```

Results:

- CP stayed alive and did not reset. The CP state word at `0xFFFC111C`
  changed from `08…0707` to `08bd0607` / `08e00607` (byte at offset `+1`
  changed `0x07` (SEARCH) -> `0x06`; byte `+0` stayed `0x07`).
- RX context `0x110F3F8C` read back exactly as parsed:
  - `+0x00` word `7fff0001` -> `+0x00=0x0001`, `+0x06=0x7FFF`;
  - `+0x0C/+0x0E` words `ffe2ffe2` -> gain `-30` (`-0x1e`) on both fields;
  - `+0x10` word `000409a8` -> NF `0x09A8`, bandwidth `0x0004` at `+0x12`;
  - `+0x14` word `7fff000f` -> mask `0x000F` at `+0x14`, `0x7FFF` at
    `+0x16`;
  - `+0x2C/+0x2E` were zero.
- DTCM buffer table at `0xF800BFE8` stayed
  `[0xFAD40000, 0xFAD40000, 0xFAD9A000, 0xFADF4000]`.
- Read-only hook PEEK32 samples while configured:
  - ring 0 `0xFAD40000` and ring 1 `0xFAD9A000` base words changed on every
    sample;
  - ring 2 `0xFADF4000` base words were initially static, but offsets
    `0xFADFC000`, `0xFAE01000` and `0xFAE08000` changed between reads two
    seconds apart, confirming all three distinct SRAM rings were active;
  - runtime descriptor at `0xF800E4C0` continued updating.
- No TX-capable mode (`p[1]&=0,1`) and no `SET_ANALOG_MODE` were used. The
  fourth logical mask bit is still the table alias slot; a fourth independent
  ring/physical antenna is not proven. This test did not stream video from the
  AMT mode-3 path; it only confirmed configuration acceptance and ring
  activity.
- **Restoration (`LIVE`).** After the test, the clean volatile images
  (`normal_adb_plain.img`, `cp_analog_plain.img` SHA-256 `3d814057…`,
  `info_plain.img`) plus the fixed-gain `-60_-50_-80` volatile `rf_nvram`
  copy were reloaded via `pigeon_bringup.py --keepalive`; the phase-I8 sender
  was restarted with the clean-hook SEARCH image. The Tinkerglass analog
  path returned to `fps=60`, `locked=1`, `color=1`, `rows=240`,
  `good_gate=1`, with `GUI plane hidden` / `idle keep-awake: busy`; the
  installed analog daemon hash still matched `/data/tinkerglass/current/index`.
  No `/cali`, `/vendor`, `/system` or persistent partition write was made.

## Remaining unproven and next safe checks

- Exact mask-bit-to-ring mapping (`0x01/0x02/0x04/0x08`), pairs (`0x0C`) and
  `p[12]=0..3` / `p[0]>>4=0..15` require a fresh volatile SEARCH boot per
  point (or a cold reboot); do not re-send `0x12` in place after entering AMT
  mode 3 (prior live attempts reset the CP).
- A fourth independent physical antenna or RXDFE ring is not established by
  the four-slot table, four-column SPI LUT or four-bit mask alone; it needs
  hardware/antenna documentation or matched RF measurements.
- Streaming all three rings for live video is not implemented: current phase
  sender/daemon use chain0 via the RTA7 hook in SEARCH; chain1/chain2 read
  tooling exists only as partial capture/read paths.
- Finishing the X164 handler/scheduler decode needs a CEVA-X1643 SLEIGH
  processor or complete instruction/operand decoder (the X1622 16-bit and
  zero-low-byte 32-bit oracles are only hints).
