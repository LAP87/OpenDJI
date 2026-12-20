# Firmware and media

[All findings](../README.md) · [Function index across releases](../reversing/FUNCTION_INDEX.md)

[O3 and O4 compatibility](o3-compat-on-goggles.md) compares official support with firmware evidence.

## Builds by model

| Goggles | Start here | Related evidence |
|---|---|---|
| G2 | [ZV900 matrix](zv900-firmware-matrix.md) | [Media and playback](../mods-and-ui/g2-media.md) |
| G3 | [Build requirements](g3-build-support-requirements.md) | [Build variants](../sdr/sparrow2-g3-1600-variants-and-selinux.md) |
| N3 | [ZV300 matrix](zv300-firmware-matrix.md) | [Storage and recording](n3-on-device-storage.md) · [Recovery evidence](../root-and-security/n3-recovery-evidence.md) · [Decompilation closeout](zv300-decompilation-closeout.md) |

## Catalog and analysis notes

| Document | Summary | Status |
|---|---|---|
| [`firmware/zv900-firmware-matrix.md`](zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000`, sizes/SHA-256, 01.05 root target, 01.13 module, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified |
| [`firmware/zv900-ghidra-pass.md`](zv900-ghidra-pass.md) | Full offline Ghidra 12.2 pass over ZV900: 9 host ELFs + 132 Pigeon rootfs ELFs + 6 ARM raw images (147 programs, 139,550 functions), key SDR/DUSS/AMT/boot functions, raw load addresses; DSP `X164/X450/X451` unsupported | ✅ offline |
| [`firmware/zv300-firmware-matrix.md`](zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/decompilation-map.md`](decompilation-map.md) | ZV300 `0900` system inventory and subsystem map; corrected coverage counts (`587` canonical / `603` unique ELF; `381,558` rows, 11 baseline failures) and closeout pointer | ✅ STATIC |
| [`firmware/zv300-decompilation-closeout.md`](zv300-decompilation-closeout.md) | N3 `01.00.0900` decompilation coverage closeout: `zv300-0900-plus` tag **647 programs / 506,559 rows / 506,558 non-empty 64-hex hashes / 1 non-code `.rodata` false positive**; all code-bearing artifacts indexed/classified or external-blocked | ✅ STATIC / LIVE |
| [`firmware/zv300-decompilation-gaps.md`](zv300-decompilation-gaps.md) | Initial N3 decompilation coverage audit and gap inventory; closeout status supersedes section 0 | ⚠️ STATIC (historical audit) |
| [`firmware/zv300-decompilation-workplan.md`](zv300-decompilation-workplan.md) | N3 P0–P9 decompilation coverage workplan and completed closeout checklist | ✅ STATIC / LIVE |
| [`firmware/zv300-post-closeout-deep-dives.md`](zv300-post-closeout-deep-dives.md) | N3 post-closeout deep dives: 14/15 residual failures recovered; Sparrow2 checksum resolution (`35/35` containers / `48/48` chunks verified after clean kickoff-skip capture; earlier `29/48` audit preserved as historical); OP-TEE `fw_util` TA/keyrepo tests (`1,280` tests / `320` keys, 0 pass; signed-only `.fw.sig` verified); CEVA-X record-container correction + deep-dive #2 (`592,688` code cells, `333,554` `.cells` remaining, external code at `0x73340000`) | ✅ STATIC / LIVE / external blockers |
| [`firmware/n3-sd-os-selinux-permissive.md`](n3-sd-os-selinux-permissive.md) | N3 SD-card OS SELinux-permissive (`enforce=0`) evaluation: permissive boot verified; AP-side proc/debugfs/files exposed, but AP boot-chain key, N3 TBIE key/keyrepo, Sparrow2 SWD/JTAG+TRACE32 and CEVA-X decoder blockers unchanged; `/dev/mem` RAM still blocked by `CONFIG_STRICT_DEVMEM`, `/dev/fmem` read-only | ✅ LIVE (AP side only; no blocker reduction) |

For analog video, see [host CPU and media service observations](analog-cpu-re.md).
