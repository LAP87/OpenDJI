# tools/o4 — O4 Air Unit / O4 Air Unit Pro bench helpers

Host-side helpers for the first owned-hardware O4 tests. They are scoped to
the air-side findings in [`../../findings/o4/README.md`](../../findings/o4/README.md)
and the test plan in
[`../../findings/o4/o4-drone-test-plan.md`](../../findings/o4/o4-drone-test-plan.md).

Everything is **dry-run by default**; transmitting or writing requires
explicit flags. The tools select the air unit by USB `iProduct` prefix
(default `O4`) because O4 air units share `2ca3:0020` and the factory-default
serial with goggles / SDR units.

## Scripts

| Script | Writes to device | Purpose |
|---|---|---|
| `o4_identify.py` | no | USB enumeration, `00/01` version sweep on the air-side host map, optional `00/4F` identity XML pull, optional beacon listen |
| `o4_adb_enable.py` | `/data/dji/boot-adb.sh` (session only, opt-in) | Guarded `dji_blackbox` `19/31` root probe + ADB composition activation |
| `o4_recon.py` | no | Read-only root-ADB capture of props, cmdline, partitions, SELinux, modem hashes and small config files |
| `o4_common.py` | — | Shared payload/injection helpers and USB discovery |
| `test_o4_tools.py` | — | Offline unit tests (no pyusb/device) |

## Read-only identification

```sh
python3 tools/o4/o4_identify.py
python3 tools/o4/o4_identify.py --sweep --timeout 0.2 --listen 3
python3 tools/o4/o4_identify.py --bus 1 --address 3 --xml --xml-out /tmp/o4-identity.xml
```

The default target list covers the air-side hosts observed in
[`findings/o4/o4-air-unit-hardware.md`](../../findings/o4/o4-air-unit-hardware.md)
and [`findings/o4/sdr2-dt501-hardware.md`](../../findings/o4/sdr2-dt501-hardware.md).
O4 Air Unit Pro addresses are not yet verified; use `--sweep` on the Pro.

## Session root + ADB

```sh
# Show the frames and script that would be used:
python3 tools/o4/o4_adb_enable.py

# Probe only (read-only shell oracle):
python3 tools/o4/o4_adb_enable.py --probe-only --send --yes

# Full session root + ADB (writes /data/dji/boot-adb.sh, switches USB composition):
python3 tools/o4/o4_adb_enable.py --send --yes
```

Expected on O4 Air Unit build `29696`: probe replies `e8`/`00`, the script
verifies with `00`, and the unit re-enumerates with
`rndis,mass_storage,bulk,acm,adb`. Stop on `e0` / `d6` / `d7`; the Pro build
may differ. RNDIS is inert on the O4 stock config, so ADB is over USB-C. The
change is runtime-only and reverts on power cycle.

## Recon capture

```sh
python3 tools/o4/o4_recon.py --out ~/o4-recon/lite-$(date +%Y%m%d)
```

Requires session root ADB (`id -u` = 0) and `ro.product.device` starting
`e3t_za530` unless `--force` is passed. The manifest records hashes and
selected properties, not the serial number. For a partition backup use the
explicit O4 partition list in the test plan; do not assume the goggles
partition table.

## Offline tests

```sh
python3 -m unittest discover -s tools/o4 -p 'test_*.py' -v
```

See [`../../CONTRIBUTING.md`](../../CONTRIBUTING.md) and
[`../../findings/root-and-security/README.md`](../../findings/root-and-security/README.md)
before committing captures: no serials, keys, firmware images or vendor
binaries.
