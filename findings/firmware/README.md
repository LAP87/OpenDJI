# Protocol & Firmware — Firmware

Category index for findings under `findings/firmware/`. Status badges follow [`findings/README.md`](../README.md).

| Document | Summary | Status |
|---|---|---|
| [`firmware/zv900-firmware-matrix.md`](zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000`, sizes/SHA-256, 01.05 root target, 01.13 module, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified |
| [`firmware/zv900-ghidra-pass.md`](zv900-ghidra-pass.md) | Full offline Ghidra 12.2 pass over ZV900: 9 host ELFs + 132 Pigeon rootfs ELFs + 6 ARM raw images (147 programs, 139,550 functions), key SDR/DUSS/AMT/boot functions, raw load addresses; DSP `X164/X450/X451` unsupported | ✅ offline |
| [`firmware/zv300-firmware-matrix.md`](zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/decompilation-map.md`](decompilation-map.md) | ZV300 `0900` 601-ELF inventory (`335,189` functions), subsystem map, `wlm_cfg.json` & `disp_agent` glue | ✅ |
| [`firmware/o3-compat-on-goggles.md`](o3-compat-on-goggles.md) | Why G3 receives O3 and N3 does not: release dates, `UFIE` container delta, numeric `multi_type_compatibility` table, N3 read-only DUML probe, three-gate verdict, CRC correction | ⚠️ static + one probe |

## Additional reports

| Document | Summary | Status |
|---|---|---|
| [`g3-build-support-requirements.md`](g3-build-support-requirements.md) | Goggles 3 build support requirements (moved from `docs/`). | see document |
| [`n3-on-device-storage.md`](n3-on-device-storage.md) | Goggles N3 on-device storage and recording (moved from `docs/`). | see document |
