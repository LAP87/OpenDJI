# Reversing

Category index for reversing artifacts under `findings/reversing/`.

- [`FUNCTION_INDEX.md`](FUNCTION_INDEX.md) — cross-version decompile function matrix and searchable index.
- `index/` — per-build CSV.GZ function indexes linked from `FUNCTION_INDEX.md`.

Status badges follow [`findings/README.md`](../README.md).

[Raw G3 mask-ROM analysis](raw/g3-maskrom/README.md) contains the original report and decompiler output.

## ZV900 (Goggles 2) closure index

- [`index/zv900-0105-plus.csv.gz`](index/zv900-0105-plus.csv.gz) — **627 programs / 446,001 functions** (366,997 named symbols) covering the live unit build `10.00.81.84` (`/system` + `/vendor`, Pigeon rootfs, 6 raw ARM images, TA ELF; 9 documented failures).
- Related notes: [`../firmware/zv900-ghidra-pass.md`](../firmware/zv900-ghidra-pass.md), [`../firmware/zv900-decompilation-gaps.md`](../firmware/zv900-decompilation-gaps.md), [`../firmware/zv900-decompilation-workplan.md`](../firmware/zv900-decompilation-workplan.md), [`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md).
