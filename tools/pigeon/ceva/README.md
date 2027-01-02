# `tools/pigeon/ceva/` — G2 Pigeon CEVA-X offline helpers

Host-only, clean-room helpers for the Pigeon `cp.img` CEVA-X record containers
(`X164`, `X450`, `X451`). They never open a device, flash, load DSP images or
transmit RF. The full findings, loader control-flow map and limits are in
[`findings/dsp/g2-pigeon-tracks.md`](../../../findings/dsp/g2-pigeon-tracks.md).

Inputs are local read-only image/container dumps (`cp_X164.bin`, `cp_X450.bin`,
`cp_X451.bin`) and reference checkouts under `references/repos/`:

- E420Z CEVA-X SDK (AGPL, reference-only),
- OpenOFDM `fw/dsp` (MIT clean-room decoder comparison),
- FreeFPV public X1622 oracle tables (facts read-only),
- MangoLambda `xc-dsp-toolbox` atlas (AGPL, reference-only).

No reference code is copied into OpenDJI.

## Files

- `g2_ceva_common.py` — 32-byte record parser, typed segment reassembler and
  16-byte line reversal (`mem_to_exec_cells`).
- `g2_decoder_report.py` — coverage report for E420Z SDK, OpenOFDM and the
  cached public X1622 oracle; writes `ceva-out/decoder_coverage.json` and
  `decoder_report.md`.
- `g2_oracle_reversed.py` — builds line-reversed type-1 listings with FreeFPV's
  public X1622 oracle helper.
- `g2_ext_decoder.py` — extended clean-room walker with explicit `0x3Dxx`
  packet-header handling and 16-bit oracle lookup.
- `sim_sched.py` — HaloOS-rules scheduler/simulator PoC (text-level, not a
  bit-accurate ISA simulator), 9 self-tests.
- `artifacts/` — clean-room `sign_of_life` (80 B) and `mrc4_scalar_combine`
  (704 B scalar correctness fixture) sources and binaries.
- `test_kernel_artifacts.py` — assembles/simulates those artifacts with the
  local E420Z reference SDK and verifies them against a Python reference.

## Commands

Path overrides: `OPENDJI_REFS` (default `references/repos` under the repo
root), `PIGEON_CP_DIR` (default `pigeon-cp`), `CEVA_OUT` (default `ceva-out`),
`CEVA_SDK` (default `<OPENDJI_REFS>/E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm`).

```sh
python3 tools/pigeon/ceva/sim_sched.py
python3 tools/pigeon/ceva/test_kernel_artifacts.py
PIGEON_CP_DIR=/path/to/pigeon-cp python3 tools/pigeon/ceva/g2_decoder_report.py
```

Limits: FreeFPV X1622 coverage is a public-table upper bound, not proven G2
XC4500 semantics; the scheduler is not bit-accurate; no X450/X451 load/start
path has been verified. Recorded results are in
`findings/dsp/data/g2-pigeon-decoder-coverage.json`,
`g2-pigeon-sim-sched-selftest.json` and `g2-pigeon-kernel-artifacts.json`.
