# `sdr/m7usb` — faster data path out of the Sparrow2 AP

Prototype code for raising the AP → host USB throughput above the measured
**25 MB/s**. The analysis, the ranked options and the bench plan are in
[`findings/sdr/m7-usb-throughput.md`](../../findings/sdr/m7-usb-throughput.md);
this file is only "what is here and how to run it".

Nothing here touches the stock firmware. The one edit outside this directory
is a build-time macro in `sdr/s2_ap_hook.c` (`ODJI_USB_XFER_CHUNK`).

## Contents

| File | Purpose |
|---|---|
| `trb.h`, `trb.c` | DWC3 TRB encoding (byte-for-byte what the stock driver writes) + a TRB ring that refuses to overwrite a live TRB + the endpoint throughput model |
| `test_trb.c` | host unit tests for the above (60 checks) |
| `urbq.h`, `urbq.c` | depth-N bulk-IN pipeline state machine; the host-side change, with no ioctls in the logic |
| `test_urbq.c` | queue invariants + a discrete-event device simulation that reproduces the analytic model independently |
| `s2_usb_bench.c` | freestanding aarch64 probe: `--mode bench\|streamraw\|read`, `--depth N`, `--chunk S` |
| `disasm.py` | static helper for the AP image (listing / string / xref) |
| `build.sh` | host tests + Cortex-M7 compile check + aarch64 tool |

## Build and test

```sh
cd sdr/m7usb
./build.sh            # host tests, M7 compile check, aarch64 tool
./build.sh host       # just the unit tests
```

Requires `gcc` for the tests, `arm-none-eabi-gcc` (or clang+lld) for the M7
check, and `clang` for the aarch64 tool. Output goes to `build/`, which is
gitignored; nothing is written to `/tmp`.

`disasm.py` needs `python3-capstone`:

```sh
python3 disasm.py str "usb%dbulk%d"      # find a string and who references it
python3 disasm.py xref 0x11ad0           # PC-relative and literal-pool refs
python3 disasm.py listing 0x1287c 0x129c0
```

## Running the bench tool on the goggles

The tool needs the device node (root) and iface 10 to itself — stop
`s2_sdr_daemon` first. Pass the node explicitly; it does no enumeration.

```sh
adb push build/s2_usb_bench /data/local/tmp/
adb shell 'chmod +x /data/local/tmp/s2_usb_bench'
adb shell 'lsusb -t | grep -A1 2ca3'        # note BBB/DDD -> /dev/bus/usb/BBB/DDD

# baseline (the number every earlier doc used)
adb shell '/data/local/tmp/s2_usb_bench --dev /dev/bus/usb/002/005 \
           --mode bench --addr 0x731d8000 --bytes 0x800000 --chunk 65536 --depth 1'
# the experiment that matters: 1 MiB chunks
adb shell '/data/local/tmp/s2_usb_bench --dev /dev/bus/usb/002/005 \
           --mode bench --addr 0x731d8000 --bytes 0x800000 --chunk 1048576 --depth 1'
```

For the 1 MiB run the AP hook must be the `-DODJI_USB_XFER_CHUNK=1048576u`
build, otherwise `usb_send_all()` silently re-splits to 64 KiB and the result
looks like "per-byte cost" when it is not.

Decision table, expected numbers and the follow-up steps:
`findings/sdr/m7-usb-throughput.md` §7.
