# Fast gain: the radio chips' own gain registers

The analog mode so far changed gain the way DJI does: pick a band in the gain
table, force the search into its held state, let the L1 core open a new receive
window with the new value. That costs a picture — three video lines, about
200 µs — and at 10 MHz with four receivers it eventually trips an assert in the
L1 core and restarts the radio (observed after 256, 467, 995 and 1598 changes in
a stress run).

A change written straight into a radio chip's gain register is in the samples
within two frames instead (0.26 ms per frame with four antennas, 0.53 ms with
fewer), and costs no picture at all. 12 600 such writes ran back to back on the
bench without a restart.

## Where the value lives

Each radio chip hangs on a serial bus that the L1 core programs when it opens a
receive window. Inside the window, every input has a gain register of its own.
With input `i`:

```c
RF_BUS(i)      = 0x52008800 + 0x800 * (i >> 1)
RF_GAIN_REG(i) = (i & 1) ? 0x2d00 : 0x2500
L1C_GAIN_WORD(i)  = 0x7126c028 + 4 * i   /* what the L1 core last set */
L1C_GAIN_TABLE    = 0x7126c0e0            /* the per-band table behind it */
```

The offset is `0x2500` on the even input of a chip and `0x2d00` on the odd one.

`L1C_GAIN_WORD` mirrors the value in bits 17–24 (the antenna's gain byte),
7–12 (the step asked for) and 6 (external amplifier). Reading it back is how a
writer can tell whether the core has moved the gain behind its back.

## Why it is safe

While the search is held, no window opens, and nothing else on either bus
writes. The hook therefore writes only in that state and only when the L1 core is
not talking — the buses are shared with it. The external amplifier is left
alone: switching it needs a new receive window, which is exactly the cost this
change removes.

If a window cannot be prepared, or a chip does not answer, the hook leaves the
gain alone and the stock path takes over within half a second.

## The loop

Per frame, from the peak of the samples:

| condition | action |
| --- | --- |
| peak ≥ 1536 on the 16-bit scale, or ≥ 4 of the looked-at components at that level | 12 dB down at once |
| peak ≥ 1408 for 2 ms | one step (2 dB) down |
| peak ≤ 896 for 16 ms, then every 2 ms | one step up |
| peak ≤ 224 | two steps at once |

One gain is used for all four inputs: combining them and picking the best make
their noise equal. A component that clips is not chosen by the antenna logic, so
the peak used for the decision is floored at `FG_HIGH` for such a component,
otherwise the gain would stay where a weak input needs it and a strong one would
stay shut out.

## Relation to the table path

Changing the DJI gain table alone (`0x7126c0e0`, five per-band entries) changes
which values are used, not how fast they arrive: the cost is the new receive
window plus the wait for the core, not the table lookup. The two are
complementary — the table sets the band's starting point, the register write
moves from it.

The addresses used by the current auto-gain in this repository
(`0x71277468`, five entries, stride `0x13c`) belong to a different structure and
are written through the held-state path; they are not the per-input gain words
above.

## Open questions

- N3 carries the same `za530_pro` radio stack, so the register layout is
  expected to match while the L1C-side addresses (the `0x7126xxxx` words and the
  hold words) move with the image. A port needs the N3 equivalents found before
  anything is written. The N3 L1C image does carry a register block of the same
  shape — pairs at `+0`/`+4`, spaced `0x800` (`0x52000c10/14`,
  `0x52001410/14`, `0x52001c10/14`, `0x52002410/14`, `0x52002c10/14`) — but not
  the bus base or offsets this change uses, so the mapping has to be redone per
  image rather than copied.
- G2/`zv900` uses an older radio with a different register map; nothing of this
  is expected to carry over without locating its own gain register first.
- The two-sample figure was measured on the bench with one transmitter. Flight
  behaviour, weak signals with other transmitters on the air, and an O4 link
  after it are untested as of 2026-12-12.
