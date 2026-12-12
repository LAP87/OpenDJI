# Third-party SDR stacks: what is public, what is secondhand

Notes on other people's digital/analog video work, kept separate from OpenDJI's
own measurements. Nothing here is a specification of our hardware.

## Twotoz — "Raven" (private, not shared)

Secondhand, from a Discord conversation between Twotoz and Corradon on
2026-12-12. Twotoz said the project would be shared "when it's a bit better",
so nothing has been received. Treat every line as an unverified report.

What he described of the architecture:

- **Demodulation runs on the AP** (the Cortex-M7 that our `s2_ap_hook.c`
  also runs on).
- **Decoding runs on the e3t** (the A55 application processor) using NEON.
- **"Fusion" does not fit on the AP** — he is looking at whether it can run on
  the CP instead. In our map the CP is a separate core in the Sparrow2 set
  (`cp.img`), not the AP.
- His judgement: "AP is powerful enough to do demod, fusion is too much."

Why this matters to us: it matches what we measured independently. Our ap8
route already does exactly this split (M7 discriminator, A55 baseband and
decode), and the M7 caps at roughly 5 MSPS of phase output even with the
arithmetic stubbed out (`findings/sdr/analog-intake-chroma-snr.md` §15.1).
So his split is not a shortcut, it is the only split the silicon supports, and
"fusion" (multi-antenna combining before demodulation) is the part that does
not fit there.

Open question worth asking him: whether his CP fusion is per-sample
phase-aligned combining or a selection scheme, and what transport he uses
between CP and AP. Our `combine` antenna modes are host-side and phase-aligned;
we have never run combining on a second core.

## MacieGx — Tinkerglass analog mod (public)

Public PRs, reviewed and cloned locally on 2026-12-12. See
`findings/sdr/rx-transients.md` for what we measured against his reported
bench numbers, and `findings/sdr/fast-gain-in-radio.md` for the gain-register
background.

## HDZero / Artosyn ArtLynk

Separate track: [digital video reception](../digital-video/README.md).
