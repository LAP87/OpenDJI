# SDR Transmission 2 (DT501) role profiles and USB observations

[O4 research](README.md) · [DT501 hardware reference](sdr2-dt501-hardware.md)

**LIVE · 30–31 December 2026 · One DT501 V3, Eagle 4, firmware 01.03.0603, build 35728.** The same physical unit was observed in RX and TX. A headless development installation was present during this investigation. The evidence below covers on-device configuration, file metadata and host USB enumeration. No radio profile was changed manually.

**Result.** Each of the three configuration files examined contains both role folders in the same order. In RX, all ten top-level role files share file identity with their RX counterparts. The TX observation covers USB only. No O4 Air Unit reception was demonstrated.

## Role table

**LIVE.** Parsed each JSON file from the running RX unit and compared the two folder names by array position. This table records the configured paths, without assuming which configuration a process loaded.

| File under `/system/etc/` | Bytes | Row 0 | Row 1 |
|---|---:|---|---|
| `dji.json` | 222543 | `dt501_tx` | `dt501_rx` |
| `dji_rx.json` | 199292 | `dt501_tx` | `dt501_rx` |
| `dji_tx.json` | 212481 | `dt501_tx` | `dt501_rx` |

The path to the two rows is `sdrs_agent_service.configuration.multi_type_compatibility_v2.multi_type_list.support_type`. Each row has one `firmware_list` entry. The table shows its `firmware_fold` value. The same object contains `nvram_fold` and `switch_reset`. The latter fields were identified by name only.

An exact search for the unversioned compatibility key misses the V2 object. Counting text hits for `support_type` also counts a separate event-tracking field. Counting parsed array elements avoids both errors. The numeric `pair_auto_switch` field is a sibling of `multi_type_list`. Its presence alone does not establish automatic selection.

Neither `za530_lite` nor `za530_pro` appeared in the three files checked. This result is limited to those names and files. It does not answer whether the hardware supports other radio profiles.

## File identity in RX

**LIVE.** After returning to RX, the device role query reported RX. Compared the top-level files under `/vendor/modem_firmware/sparrow2/` with the same names in its two role directories. The RX result extends the [existing file-content comparison](sdr2-dt501-hardware.md) with a filesystem identity check.

| Files | Top level versus RX | Top level versus TX |
|---|---|---|
| `ap.img` | Same file | 368672 versus 379872 bytes |
| `l1c.img` | Same file | 664256 versus 714368 bytes |
| `cp.img`, `dsp.img`, `scp.img` | Same files | Distinct files of equal size |
| `cp_nvram.bin`, `ipc.bin`, `pwr.bin`, `rf_nvram.bin`, `share_info.bin` | Matching inodes and link counts | Distinct inodes, equal sizes |

The five images were compared by device number, inode and size. A separate inode listing in the same directory tree covered all ten names. Each top-level and RX pair had a link count of two. Each TX counterpart had a link count of one. No calibration contents were needed. Equal size does not establish equal content.

```mermaid
flowchart TD
    V["V2 table in all three files"] --> T["Row 0 · dt501_tx"]
    V --> R["Row 1 · dt501_rx"]
    T --> X["Ten separate files in the RX snapshot"]
    R --> I["Ten shared file identities"]
    F["Top-level role files"] --> I
```

**HYPOTHESIS.** A role change may change the visible file mapping. The RX snapshot cannot distinguish links created at image build time from runtime selection or a change of mounted slot. The running slot was not recorded. A comparison would need role, slot and file identity from each boot. Raw inode numbers across different filesystems are insufficient.

## USB observations

**LIVE.** Recorded the physical role and selected USB function alongside Windows plug-and-play hardware IDs and compatible IDs. The unit restarted on a role change. The two captures differed in both role and USB function.

| Observation | RX with camera and ADB | TX with USB Native selected |
|---|---|---|
| VID:PID | `2ca3:0023` | `2ca3:0020` |
| MI00 | Camera | RNDIS |
| MI02 | Media | Mass storage |
| MI05 | ADB | Vendor-specific FF/43/01 |
| MI03, MI04, MI06, MI07 | Absent from this capture | Vendor-specific FF/43/01 |
| ADB device listed | Yes | No |

**EXTERNAL.** The [DT501 hardware reference](sdr2-dt501-hardware.md) also reports `2ca3:0020` on RX in another USB configuration. A product ID alone cannot identify the physical role. The TX capture does not establish whether other TX configurations offer ADB.

## Runtime cross-check

**LIVE.** In RX, the role query returned `rx` while init reported both GUI services and the SDR agent running. GUI process presence alone is therefore ambiguous. The three JSON files had distinct inodes, and their service key sets differed despite the identical folder mapping. Which file the running service consumed remains open.
