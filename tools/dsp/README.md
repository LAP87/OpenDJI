# `tools/dsp/` — CEVA-X static decoder audit helpers

Offline-only helpers for the CEVA-X DSP track. They do not access a device,
loader or debug probe and do not vendor the external E420Z SDK (AGPL-3.0).

- [`ceva_x_static.py`](ceva_x_static.py) — original OpenDJI rule implementation and
  CLI for the conservative decoder-extension tiers:
  - generalized `SC.out`/`SC.in` CPM fields, exact fixed/2-cell bit-14 variants;
  - `parallel_vector_form`: bit-14 2-cell variants in the SDK 3-cell extension
    families whose following cell is not the documented extension cell
    (`0x3808` for `VB.vadd16/vsub16/vadd32/vsub32/vand/vxor`, `0x3E00..0x3E03`
    for `LS0.vstdw`);
  - `0x3C81` `SQ.modlci lci0-1` and `0x3Dxx` packet-header metadata.
  Pass an external SDK checkout with `--sdk PATH` or `CEVAX_SDK`:
  ```sh
  python3 tools/dsp/ceva_x_static.py --sdk /path/to/Dji-N3-ceva-x-dsp-sdk-asm-dsm \
      --rules audit dsp_BLLK.bin
  ```
  For a typed N3 record container it decodes the main type-1 payload at base 0
  and any type-1 external records at their load address; for a flat image
  (Pigeon `cp_X*.bin`) it decodes the whole image at `--base` (default 0).
- `test_ceva_x_static.py` — host unit tests for the rule helpers, container
  parser and synthetic stream. Optional integration coverage reads
  `CEVAX_SDK`, `OPENDJI_SAFE_ROOT` and `OPENDJI_ARCHIVE_ARTIFACTS` and is
  skipped when those roots are absent:
  ```sh
  python3 -m unittest discover -s tools/dsp -p 'test_*.py' -v
  ```

Coverage results and blockers are recorded in
[`findings/dsp/static-coverage-audit.md`](../../findings/dsp/static-coverage-audit.md)
and [`findings/dsp/tooling.md`](../../findings/dsp/tooling.md) §8.
