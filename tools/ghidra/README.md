# Ghidra headless summary script

`ExportSummary.java` is a reusable Ghidra 12.2 post-script for the OpenDJI
offline passes. It writes, per imported program:

- `<program>.summary.txt`: language, image base, executable path, function
  count, the full function table, the symbol table, and interesting strings
  (`sdr`, `duss`, `amt`, `popen`, `usb`, `fastboot`, `secure`, `debug`, `cmd`,
  `shell`, `log_export`, `tune`, `iq`, `rf`, `dsp`, `rta7`, `sparrow`,
  `pigeon`, `blackbox`, `firmware`, `verify`, `crypto`, `gpio`, `i2c`, `spi`,
  `icc`, `uart`, `boot`, `flash`, `partition`, `md_upgrade`, `param`, `route`,
  `host`, `channel`, `dump`, `scan`, `calib`).
- `<program>.decomp.c`: up to 60 decompiled functions (all keyword matches, then
  the first 10 if fewer).

It is generic: no vendor binaries, no keys, no device access.

## Requirements

- Ghidra 12.2 (the script uses the Ghidra 12 `FunctionManager`/`Data` API).
- JDK 21. The default JDK 27 used by the system may not compile Ghidra scripts;
  set `JAVA_HOME` explicitly:

```sh
export JAVA_HOME=/usr/lib/jvm/java-21-openjdk
export PATH="$JAVA_HOME/bin:$PATH"
```

## Usage

```sh
mkdir -p /tmp/ghidra_project /tmp/ghidra_out

GHIDRA_OUT=/tmp/ghidra_out \
/opt/ghidra/support/analyzeHeadless /tmp/ghidra_project myproject \
  -import path/to/file1 path/to/file2 \
  -postScript ExportSummary.java -scriptPath tools/ghidra \
  -analysisTimeoutPerFile 300 -deleteProject
```

For a raw ARM image (no ELF header):

```sh
GHIDRA_OUT=/tmp/ghidra_out \
/opt/ghidra/support/analyzeHeadless /tmp/ghidra_project raw_tzos \
  -import normal_TZOS.bin \
  -loader BinaryLoader -loader-baseAddr 0x1F600000 \
  -processor ARM:LE:32:v7 \
  -postScript ExportSummary.java -scriptPath tools/ghidra \
  -analysisTimeoutPerFile 600 -deleteProject
```

The `-loader-baseAddr` value is the load address of the image; Ghidra reports
the function addresses rebased to it.

### Raw Cortex-M helper scripts

For small raw Cortex-M firmwares (for example the N3 `1403` GFSK radio app at
flash base `0x1000`) that have a vector table but no symbol table:

- `CortexMVectors.java [base]` — seed the vector table handlers and entry
  point (default base `0x1000`).
- `SeedFuncs.java <addr>...` — disassemble and create additional function
  entries (e.g. handler-table targets).
- `Xrefs.java <addr>...` — print references to chosen addresses.

```sh
analyzeHeadless /tmp/proj raw \
  -import app.bin -loader BinaryLoader -loader-baseAddr 0x1000 \
  -processor ARM:LE:32:v7 -noanalysis \
  -scriptPath tools/ghidra -postScript CortexMVectors.java 0x1000
```

## Output

```text
/tmp/ghidra_out/<program>.summary.txt
/tmp/ghidra_out/<program>.decomp.c
```

The summaries are large for big binaries (`normal_vmlinux` ~10 MB,
`cp_RTOS` ~2 MB, `libduml_frwk` ~1.7 MB); grep them for a function or string
instead of reading them whole.

## ZV900 coverage

The 2026-12-13 pass covered 9 host ELFs, all 132 unique Pigeon rootfs ELFs,
and 6 ARM raw images (`TZOS`, `vmlinux`, `RTOS`, `M0IM`, `BLLK`, `BLFA`); the
three custom DSP images (`X164`, `X450`, `X451`) have no Ghidra processor and
were skipped. See
[`findings/firmware/zv900-ghidra-pass.md`](../../findings/firmware/zv900-ghidra-pass.md).
