# Function index (cross-version decompile matrix)

Searchable index of the AArch64 user-space binaries in the ZV300 (Goggles N3) and ZV902 (Goggles 3) system images. Every function below was decompiled with Ghidra headless from the decrypted images, normalised (comments and whitespace stripped, Ghidra-local identifiers replaced positionally) and hashed, so the same routine can be followed across firmware releases.

## What is in here

- `index/<version>.csv.gz` — one row per function: `binary,addr,addr_hex,size,hash,name`.
- Addresses are ELF virtual addresses inside that specific binary, not file offsets and not absolute device addresses.
- `hash` is the normalised body hash; identical hashes across versions mean the function body did not change.
- Ghidra-generated placeholder names (`FUN_…`, `thunk_…`, `switchD_…`) are kept so the table is complete, but only real symbols are meaningful for searching.

## Coverage

| Version | Device / build | Binaries | Functions | Named symbols | Index file |
|---|---|---:|---:|---:|---|
| `fw-0112` | Goggles N3 (ZV300) 01.00.0112 | 16 | 58,455 | 58,019 | [`fw-0112.csv.gz`](index/fw-0112.csv.gz) |
| `fw-0200` | Goggles N3 (ZV300) 01.00.0200 | 16 | 57,492 | 57,057 | [`fw-0200.csv.gz`](index/fw-0200.csv.gz) |
| `fw-0300` | Goggles N3 (ZV300) 01.00.0300 | 16 | 58,796 | 58,358 | [`fw-0300.csv.gz`](index/fw-0300.csv.gz) |
| `fw-0400` | Goggles N3 (ZV300) 01.00.0400 | 16 | 58,799 | 58,359 | [`fw-0400.csv.gz`](index/fw-0400.csv.gz) |
| `fw-0500` | Goggles N3 (ZV300) 01.00.0500 | 16 | 59,305 | 58,868 | [`fw-0500.csv.gz`](index/fw-0500.csv.gz) |
| `fw-0600` | Goggles N3 (ZV300) 01.00.0600 | 16 | 59,493 | 59,055 | [`fw-0600.csv.gz`](index/fw-0600.csv.gz) |
| `fw-1000` | Goggles N3 (ZV300) 01.00.1000 | 16 | 63,625 | 63,187 | [`fw-1000.csv.gz`](index/fw-1000.csv.gz) |
| `fw-1400zv902` | Goggles 3 (ZV902) 01.00.1400 | 16 | 62,355 | 61,973 | [`fw-1400zv902.csv.gz`](index/fw-1400zv902.csv.gz) |
| `zv300-0900` | Goggles N3 (ZV300) 01.00.0900 | 16 | 63,459 | 63,021 | [`zv300-0900.csv.gz`](index/zv300-0900.csv.gz) |

Totalt **541,779 funktioner** i **144** binärer, **9,115** av dem har identisk kropp i samtliga versioner.

## Binaries covered

| Binary | Surface |
|---|---|
| `adbd` | ADB daemon (debug bridge, root shell surface) |
| `dji_agent` | DJI agent service |
| `dji_amt` | DJI AMT service |
| `dji_blackbox` | Blackbox logging and export paths |
| `dji_fw_verify` | Firmware signature verification |
| `dji_glasses` | Goggles display/UI service |
| `dji_media_server` | Media server |
| `dji_network` | Networking stack |
| `dji_sdrs_agent` | SDR agent (radio control) |
| `dji_sec` | Security policy / SELinux glue |
| `dji_sys` | Main system service (largest DJI surface) |
| `dji_upgrade` | Upgrade path |
| `libMediaServerCommon` | Shared media server library |
| `libapp_util` | Application utility library |
| `libduml_frwk` | DUML protocol framework |
| `libew_gls` | Goggles RF/SDR library |

## Symbols present in every release

Named functions whose normalised body hash is identical in all 9 versions. Good starting points when looking for a hook or a behaviour that survived several OTAs; look up the per-version address in the CSV.

| Function | Body hash |
|---|---|
| `AdbLogger` | `5100f70a23be0840` |
| `DJI_ProStruct_Init` | `0f7b408e8cdb0476` |
| `DeviceCameraLegacyDjiCameraValue_GetFunc` | `db2b4636a53071fd` |
| `DeviceCameraLegacyDjiCamera_OnGetValue` | `64f2a70e2ff54d00` |
| `DeviceCameraLegacyDjiCamera_OnSetValue` | `fadc12c7d9fc03d7` |
| `DeviceEventTrackLocalPlay_OnGetIsDJIVideo` | `d08d0f11fec673a8` |
| `DeviceFlycontrolGlassesSensorsCaliFgRpmStateActive_GetFunc` | `0aa82b6091367f58` |
| `DeviceFlycontrolGlassesSensorsCaliGetParamsType_GetFunc` | `b4c4901e6572f911` |
| `DeviceFlycontrolGlassesSensorsCaliGlassesCompassGetStatus_GetFunc` | `cb290f6d4926cf06` |
| `DeviceFlycontrolGlassesSensorsCaliGlassesImuGetStatus_GetFunc` | `3a11328427afa7e5` |
| `DeviceFlycontrolGlassesSensorsCaliGlassesStartCompassCaliAck_GetFunc` | `ba91f1eb37ab6a47` |
| `DeviceFlycontrolGlassesSensorsCaliGlassesStartImuCaliAck_GetFunc` | `b767194f245c68c0` |
| `DeviceFlycontrolGlassesSensorsCaliSetParamsType_GetFunc` | `4ee5ad4366352134` |
| `DeviceFlycontrolGlassesSensorsCaliSetStartGlassesCompassCali_GetFunc` | `95365b87211098b5` |
| `DeviceFlycontrolGlassesSensorsCaliSetStartGlassesImuCali_GetFunc` | `0deb049a8e2bf7a3` |
| `DeviceFlycontrolGlassesSensorsCaliSetStopGlassesCompassCali_GetFunc` | `5625b20a6fa4d51f` |
| `DeviceFlycontrolGlassesSensorsCaliSetStopGlassesImuCali_GetFunc` | `302a9a3a9f36799a` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetFgRpmStateActive` | `0f2f7050edee2f8d` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetGetParamsType` | `65d23846f43e63af` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetGlassesCompassGetStatus` | `0bce243e622084cc` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetGlassesImuGetStatus` | `7b4971dc3fc20195` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetGlassesStartCompassCaliAck` | `4255b38a6aa5560b` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetGlassesStartImuCaliAck` | `6bfe8c4b27870f9e` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetSetParamsType` | `ef97b277cf64908f` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetSetStartGlassesCompassCali` | `944e45010eb92f37` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetSetStartGlassesImuCali` | `3e2e63587f25c941` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetSetStopGlassesCompassCali` | `3d8236091f9cff50` |
| `DeviceFlycontrolGlassesSensorsCali_OnGetSetStopGlassesImuCali` | `d706818126cc3241` |
| `DeviceFlycontrolGlassesSensorsGlassesCompassStatus_GetFunc` | `7edb54372c83fdac` |
| `DeviceFlycontrolGlassesSensorsGlassesImuCaliProgress_GetFunc` | `e66ea3fab67065d4` |
| `DeviceFlycontrolGlassesSensorsGlassesImuCaliState_GetFunc` | `e2bec2b588d789dd` |
| `DeviceFlycontrolGlassesSensorsGlassesImuImageIndex_GetFunc` | `3d074d4439921cdb` |
| `DeviceFlycontrolGlassesSensorsGlassesStopCompassCaliAck_GetFunc` | `c4133b4439db911a` |
| `DeviceFlycontrolGlassesSensors_OnGetGlassesCompassStatus` | `d1bc65e61511a0d6` |
| `DeviceFlycontrolGlassesSensors_OnGetGlassesImuCaliProgress` | `0a2f016ebb4cb920` |
| `DeviceFlycontrolGlassesSensors_OnGetGlassesImuCaliState` | `8823a61badec416b` |
| `DeviceFlycontrolGlassesSensors_OnGetGlassesImuImageIndex` | `72ab44023911e9b5` |
| `DeviceFlycontrolGlassesSensors_OnGetGlassesStopCompassCaliAck` | `8ac5d6cf9a5e0eff` |
| `DeviceFlycontrolOsdBatteryPush_OnGetIsDjiBattery` | `11163392bbfb2e28` |
| `DeviceFlycontrolOsdBatteryPush_OnSetIsDjiBattery` | `a71f66caed27bbd1` |
| `DeviceFlycontrolSensorsCaliGetParamsType_GetFunc` | `2c6b702b389c8216` |
| `DeviceFlycontrolSensorsCaliSetParamsType_GetFunc` | `2376fe46356394d5` |
| `DeviceFlycontrolSensorsCaliSetStartCompassCali_GetFunc` | `859cabd11a38e9b3` |
| `DeviceFlycontrolSensorsCaliSetStartImuCali_GetFunc` | `0898dd0b2fa0be7e` |
| `DeviceFlycontrolSensorsCaliSetStopCompassCali_GetFunc` | `6aefe275a3370e29` |
| `DeviceFlycontrolSensorsCali_OnGetGetParamsType` | `d28f9bf08db553d6` |
| `DeviceFlycontrolSensorsCali_OnGetSetParamsType` | `ec1b3366affb4fd0` |
| `DeviceFlycontrolSensorsCali_OnGetSetStartCompassCali` | `269eae43d855c43b` |
| `DeviceFlycontrolSensorsCali_OnGetSetStartImuCali` | `732af0b867ebc7a2` |
| `DeviceFlycontrolSensorsCali_OnGetSetStopCompassCali` | `474d16ec965c42d5` |
| `DeviceFlycontrolSensorsCompassCaliStage_GetFunc` | `54b6ccceb25b07ab` |
| `DeviceFlycontrolSensorsCompassStatus_GetFunc` | `ebb4c6894cb69a76` |
| `DeviceFlycontrolSensorsImuCaliProgress_GetFunc` | `461e992fec415066` |
| `DeviceFlycontrolSensorsImuCaliState_GetFunc` | `1bcc651190a038ee` |
| `DeviceFlycontrolSensorsImuStatus_GetFunc` | `1a7c7c56908a9956` |
| `DeviceFlycontrolSensorsStartCompassCaliAck_GetFunc` | `cb2898c053c8e166` |
| `DeviceFlycontrolSensorsStartImuCaliAck_GetFunc` | `db839012b8a4274a` |
| `DeviceFlycontrolSensorsStopCompassCaliAck_GetFunc` | `a39479c77bac45ad` |
| `DeviceFlycontrolSensorsUavIMUCurrentSide_GetFunc` | `d20506694b13fe90` |
| `DeviceFlycontrolSensorsUavIMURequrieSide_GetFunc` | `30f6e0386a221d46` |
| `DeviceFlycontrolSensors_OnGetCompassCaliStage` | `e6566aaf881b0278` |
| `DeviceFlycontrolSensors_OnGetCompassStatus` | `bd5fae6b7764cfd6` |
| `DeviceFlycontrolSensors_OnGetImuCaliProgress` | `d2a1d365f1da0d72` |
| `DeviceFlycontrolSensors_OnGetImuCaliState` | `a8c943cb993a93f0` |
| `DeviceFlycontrolSensors_OnGetImuStatus` | `d21e1724e8d6da1a` |
| `DeviceFlycontrolSensors_OnGetStartCompassCaliAck` | `aa61cc71827cf8a0` |
| `DeviceFlycontrolSensors_OnGetStartImuCaliAck` | `96f080d4d7909871` |
| `DeviceFlycontrolSensors_OnGetStopCompassCaliAck` | `40fefbbd55a3b305` |
| `DeviceFlycontrolSensors_OnGetUavIMUCurrentSide` | `58e038e5dbe54c3e` |
| `DeviceFlycontrolSensors_OnGetUavIMURequrieSide` | `f085014201693a34` |
| `DeviceGeoSenseDatabase_OnGetupgradeAck` | `f6719910a0dc6afc` |
| `DeviceGeoSenseDatabase_OnGetupgradeProgress` | `7e49df376d3ca795` |
| `DeviceGeoSenseDatabase_OnGetupgradeRequest` | `82121b65879beaba` |
| `DeviceGeoSenseDatabase_OnGetupgradeStatus` | `b4fd0bce3968b69c` |
| `DeviceGeoSenseDatabase_OnSetupgradeAck` | `4df23019ec1fdf96` |
| `DeviceGeoSenseDatabase_OnSetupgradeProgress` | `534f068c17a71582` |
| `DeviceGeoSenseDatabase_OnSetupgradeStatus` | `e30338c7b0b183b9` |
| `DeviceGeoSenseDatabaseupgradeAck_GetFunc` | `4fc0cd4ff4de9593` |
| `DeviceGeoSenseDatabaseupgradeProgress_GetFunc` | `dcb0b7165987c863` |
| `DeviceGeoSenseDatabaseupgradeRequest_GetFunc` | `a529f8acf1db49e5` |

… och 293 fler (samma urval via `hash`-kolumnen i CSV-filerna).

## Searching

```sh
# var finns adb_shell / vilka versioner har den?
zcat findings/reversing/index/*.csv.gz | grep -i 'adb_shell'

# alla symboler i ett subsystem, per version
zcat findings/reversing/index/fw-1400zv902.csv.gz | grep ',dji_sec,' | cut -d, -f6 | sort -u | less

# hitta en funktion som finns i alla versioner (stabil hook-kandidat)
zcat findings/reversing/index/*.csv.gz | awk -F, 'NR>1{print $5","$6}' | sort -u | cut -d, -f2 | sort | uniq -c | awk '$1==9'
```

## Related research

- [G3 root and comparison](../root-and-security/g3-root-and-comparison.md) — root paths, hook addresses, DUML behaviour on ZV902 vs ZV300
- [DUML and DUSS](../protocol/duml-and-duss.md) — command framing, address maps, gated service calls
- [SDR / analog](../../sdr/README.md) — radio control, RXDFE channels, FM-CVBS demodulator
- [Mods and UI](../mods-and-ui/) — display compositor, input mapping, on-device hooks
- [Firmware matrix](../firmware/zv300-firmware-matrix.md) — release list, hashes, what changed between OTAs

## Notes

- The matrix covers the 16 Tier-A binaries per version (root/upgrade/ADB/DUML/security surface). The full image contains 600+ ELFs; see the firmware matrix for what is extracted.
- Function bodies were decompiled, not executed; a matching hash means identical normalised decompiler output, which is strong but not cryptographic evidence of identical machine code.
- Addresses shift between releases. Use the hash to follow a routine, then read the per-version address from the CSV.
