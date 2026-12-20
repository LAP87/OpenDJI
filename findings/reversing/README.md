# Reversing

Category index for reversing artifacts under `findings/reversing/`.

- [`FUNCTION_INDEX.md`](FUNCTION_INDEX.md) — cross-version decompile function matrix and searchable index.
- `index/` — per-build CSV.GZ function indexes linked from `FUNCTION_INDEX.md`.
- [`index/zv902-1400-plus.csv.gz`](index/zv902-1400-plus.csv.gz) — additive G3 fw `1400` static closeout tag: **966 programs, 689,598 rows, 522,548 named** (859 system/vendor ELF programs + 104 ARM radio programs: 7 live cores/LK + 43 `zv902-*` variant payloads + 7 older `ddd-*` bootloader LKs + 47 historical `ddd-*` payloads + G3 crash kernel `Image_k2` + ramdisk x86-64 `usr/bin/busybox` + old vendor `g3_vendor_0029__iriscfg`; 1 documented non-code `.rodata` empty hash; all 17 `fw-1400` failures, 3 initial radio CP2 failures and 1 historical CP2 residual recovered); see [`../firmware/zv902-decompilation-closeout.md`](../firmware/zv902-decompilation-closeout.md).
- [`index/fw-1600-full.csv.gz`](index/fw-1600-full.csv.gz) — full G3 `01.00.16.00` (build 38460) delta index: 135 changed/new ELF programs, **136,274 rows, 0 failures/empty hashes** (13 reused partial + 122 new; not included in the cross-version totals); see [`../firmware/zv902-1600-full.md`](../firmware/zv902-1600-full.md). The earlier 13-program subset remains as [`index/fw-1600-partial.csv.gz`](index/fw-1600-partial.csv.gz) (17,042 rows; [`../firmware/zv902-1600-partial.md`](../firmware/zv902-1600-partial.md)).
- [`index/zv902-1600-radio-new.csv.gz`](index/zv902-1600-radio-new.csv.gz) — G3 `01.00.16.00` Sparrow2 radio delta index: **17 new ARM/Thumb programs, 23,589 rows, 45 named, 0 failures/empty hashes** (3 `l1c_L1C2` residuals recovered; 0 collisions with the plus index); see [`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md).
- [`index/fw-1600-image-k2.csv.gz`](index/fw-1600-image-k2.csv.gz) — G3 `01.00.16.00` crash kernel `Image_k2` raw AArch64 index: **17,154 rows, 0 failures/empty hashes**, 64-hex normalized bodies; vs 1400, 17,147 identical + 7 string-literal-only changed bodies and 35,923 identical kallsyms symbols (System.map in [`../firmware/data/zv902-1600-image-k2-System.map.gz`](../firmware/data/zv902-1600-image-k2-System.map.gz)); see [`../firmware/zv902-1600-image-k2.md`](../firmware/zv902-1600-image-k2.md).
- [`raw/g3-mcu/`](raw/g3-mcu/README.md) — standalone G3 raw ARM Thumb MCU/GFSK indexes (`gnssmodem.bin` 644 rows @`0x50000`, `wcnmodem.bin` 4,064 rows @`0x100000`, GFSK `1403` 346 rows @`0x1000`; 5,054 rows, 0 failures/empty).
- [`raw/g3-maskrom/`](raw/g3-maskrom/README.md) — Sparrow2 LK/mask-ROM analysis with all 414 function bodies in `decompiled/` (414/414 normalized hashes match the LK index).

Status badges follow [`findings/README.md`](../README.md).

[Raw G3 mask-ROM analysis](raw/g3-maskrom/README.md) contains the original report
and all 414 decompiled LK function bodies. [Raw G3 MCU/GFSK indexes](raw/g3-mcu/README.md)
publish the GNSS, WCN and GFSK `1403` function indexes.
