# Reversing

Category index for reversing artifacts under `findings/reversing/`.

- [`FUNCTION_INDEX.md`](FUNCTION_INDEX.md) — cross-version decompile function matrix and searchable index.
- `index/` — per-build CSV.GZ function indexes linked from `FUNCTION_INDEX.md`.
- [`index/zv902-1400-plus.csv.gz`](index/zv902-1400-plus.csv.gz) — additive G3 fw `1400` static closeout tag: 869 programs, 575,825 rows (859 system/vendor ELF programs + 7 ARM radio cores/LK + G3 crash kernel `Image_k2` + ramdisk x86-64 `usr/bin/busybox` + old vendor `g3_vendor_0029__iriscfg`; 18 documented empty hashes); see [`../firmware/zv902-decompilation-closeout.md`](../firmware/zv902-decompilation-closeout.md).

Status badges follow [`findings/README.md`](../README.md).

[Raw G3 mask-ROM analysis](raw/g3-maskrom/README.md) contains the original report and decompiler output.
