# Firmware and media

[All findings](../README.md) · [Function index across releases](../reversing/FUNCTION_INDEX.md)

[O3 and O4 compatibility](o3-compat-on-goggles.md) compares official support with firmware evidence.

## Builds by model

| Goggles | Start here | Related evidence |
|---|---|---|
| G2 | [ZV900 matrix](zv900-firmware-matrix.md) | [Media and playback](../mods-and-ui/g2-media.md) |
| G3 | [Build requirements](g3-build-support-requirements.md) | [Build variants](../sdr/sparrow2-g3-1600-variants-and-selinux.md) |
| N3 | [ZV300 matrix](zv300-firmware-matrix.md) | [Storage and recording](n3-on-device-storage.md) · [Recovery evidence](../root-and-security/n3-recovery-evidence.md) |

## Catalog and analysis notes

| Document | Summary | Status |
|---|---|---|
| [`firmware/zv900-firmware-matrix.md`](zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000`, sizes/SHA-256, 01.05 root target, 01.13 module, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified |
| [`firmware/zv900-ghidra-pass.md`](zv900-ghidra-pass.md) | Full offline Ghidra 12.2 pass over ZV900: 9 host ELFs + 132 Pigeon rootfs ELFs + 6 ARM raw images (147 programs, 139,550 functions), key SDR/DUSS/AMT/boot functions, raw load addresses; DSP `X164/X450/X451` unsupported | ✅ offline |
| [`firmware/zv300-firmware-matrix.md`](zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/decompilation-map.md`](decompilation-map.md) | ZV300 `0900` 601-ELF inventory (`335,189` functions), subsystem map, `wlm_cfg.json` & `disp_agent` glue | ✅ |
| [`firmware/zv902-decompilation-gaps.md`](zv902-decompilation-gaps.md) | ZV902 (Goggles 3) decompilation coverage audit across `0029`–`1400` with the full 1600 delta: 8 releases; 2026-12-18 closure recovered `secilc`/`logd`/`su` and all 14 ELF32 binaries; 2026-12-20 closure recovered all 17 `fw-1400` substantive failures, indexed radio variant/bootloader programs, fixed live CP2 base, rebuilt older vendor images, repaired 120 disk-full-corrupted older exports (91 clean-SHA restores, 29 re-exports), swept the full 1600 tree/indexes and rebuilt all 8 `g3-matrix` JSON indexes (**4,153,305 functions / 0 failed rows**); remaining blocks are the key/TEE/OTP-blocked SoC/TEE/DSPF inner layers, CEVA-X DSP bodies/CFG, and no Frida coverage (see blockers closeout) | ⚠️ STATIC |
| [`firmware/zv902-blockers-closeout.md`](zv902-blockers-closeout.md) | G3 SoC/TEE/DSP blocker closeout audit (2026-12-20): all **23/23** blocked SoC/bootarea/TA/DSPF containers parse and pass keyless `encr_cksum`; six public o-gs `TBIE` keys fail `plain_cksum`; prior 320-candidate search 0/1,280; `normal`/`tos`/`scp`/`bootarea` inner layer, TAs and DSPF remain key/TEE/OTP-blocked (no bypass); 1600 new-DSP boundary/primary-v2 and N3 record-aware recount closed offline; exact DSP bodies/CFG still open. Data: [`data/zv902-blockers-closeout.csv`](data/zv902-blockers-closeout.csv) | ⚠️ STATIC |
| [`firmware/zv902-decompilation-closeout.md`](zv902-decompilation-closeout.md) | 2026-12-20 static closeout for fw `1400` live set, radio variants/payloads, older vendor ELFs and repaired older-release system matrices: additive `zv902-1400-plus.csv.gz` index (**966 programs / 689,598 rows / 522,548 named / 1 documented empty hash**), including 104 ARM radio programs (121,391 rows, 0 empty: live 7 + 43 variant payloads + 7 older bootloader LKs + 47 historical `ddd-*` payloads), `Image_k2`, ramdisk x86-64 busybox and old vendor `iriscfg`; LK 414/414 bodies exported; GNSS/WCN/GFSK raw MCU indexes (5,054 rows, 0 fail/empty) in `reversing/raw/g3-mcu/`; DSP record-aware segmentation + motif encodings documented in `dsp/` | ⚠️ STATIC |
| [`firmware/zv902-1600-full.md`](zv902-1600-full.md) | G3 `01.00.16.00` (build 38460, DJI `10.00.67.17`) **full `/system`+`/vendor` tree** (2,156 files, 745.3 MB; 1,007 ELF files / 840 unique hashes): 1,920 unchanged vs 1400, 213 changed, 23 new, 32 removed; **135 changed/new ELFs Ghidra-decompiled (136,274 rows, 0 failures/empty hashes)**; Iris6 identical, DSPF 6/6 changed, sparrow2 49/53/20, 39/39 hash checks; `fw-1600-full.csv.gz` | ⚠️ STATIC + live pull |
| [`firmware/zv902-1600-radio.md`](zv902-1600-radio.md) | G3 `01.00.16.00` Sparrow2 radio images: **60/60 IM\*H/TBIE containers decrypted** (12 dirs, 86 chunks, 0 failures); 68 unique plaintexts = 48 existing + 4 FreeFPV + **20 new (17 ARM + 3 DSP)**; `universal`/`wa030` new variants, `wa530` changed, all add `L1C3` (`0x731D8000`); new 17-program Ghidra index **23,589 rows / 45 named / 0 empty/failures** (3 residuals recovered); **3 new 66-record DSP containers** (44 t1/21 t2); `zv902-1600-radio-new.csv.gz` | ⚠️ STATIC |
| [`firmware/zv902-1600-image-k2.md`](zv902-1600-image-k2.md) | G3 `01.00.16.00` crash kernel `Image_k2`: vs 1400 **161 metadata-only changed bytes** (0 in function bodies), **35,923 identical kallsyms symbols**, Ghidra **17,154 rows / 0 failures/empty**, 17,147 identical + 7 string-literal-only changed bodies; `fw-1600-image-k2.csv.gz` + System.map | ⚠️ STATIC |
| [`firmware/zv902-1600-port.md`](zv902-1600-port.md) | Full 1600 port: live 38460 stock extraction + pre-free `.init` capture, second-sight 38460 PR to `earlynerd/second-sight#1`, ODJI-sd-builder G3 38460 live-verified profile + custom-OS hook (`9926392`), OpenDJI tools/mods/SDR 1600 port, deterministic multi-device selection, SELinux `/data/local/odji` staging and live mod/SDR validation | ✅/⚠️ LIVE + STATIC |
| [`firmware/zv902-1600-sdos-live.md`](zv902-1600-sdos-live.md) | G3 SD OS 1600 deep live validation: root ADB/SELinux/mounts and eMMC absence, VOP/compositor/IRIS panel frames, camera/DSP/OP-TEE readiness, DVR/G3VIDEO configuration; Real View VST mechanism mapped; live frame/VST/DVR/reboot tests blocked by concurrent-session fallback to unresponsive stock USB; `custom_os_hook` must use a separate provisioned card | ✅/⚠️ LIVE + BLOCKED |
| [`firmware/zv902-1600-partial.md`](zv902-1600-partial.md) | Earlier partial FreeFPV 1600 subset (83 files, 13 changed ELFs / 17,042 rows, symbol deltas); retained for the 13-ELF delta detail, superseded in scope by `zv902-1600-full.md` | ⚠️ STATIC |
| [`firmware/zv902-iris6-firmware.md`](zv902-iris6-firmware.md) | G3 Pixelworks Iris6 display `.fw` format parsed: 13 files / 10 unique hashes = 9 OCP packet streams (317 packets byte-exact) + 4 raw `ccf3` block files; misc-info tail decoded and matched to kernel logs; `iriscfg` LUT constants/formulas, `libpwirispq.so` negative loader result | ⚠️ STATIC |

For analog video, see [host CPU and media service observations](analog-cpu-re.md).
