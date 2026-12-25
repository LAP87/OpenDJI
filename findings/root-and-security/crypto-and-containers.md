# Container Encryption (`IM*H` v2 / `UFIE`), Flight Logs & Credentials

Summary of static and cryptographic findings across firmware containers, keys, flight records, and service credentials.

---

## 1. Firmware Container Encryption (`IM*H` v2)

| Component / Version | `enc_key` / Slot | Payload State | Notes |
|---|---|---|---|
| ZV300 `0112`–`1000` system modules (`2805`) | *(empty)* / `PRAK` | **Plaintext ZIP** (`system.new.dat.br`) | Unpackable offline with `dji_imah_fwsig -u -f` (`PRAK` RSA-3072 signature key > 2021-09 is private; 12 PRAK-2021-09 PSS/PKCS1v1.5 combos 0/12). |
| ZV300 **`1100` & `1300`** system modules (`2805`) | **`UFIE`** | **Encrypted offline; decryptable on-device** | None of the 6 leaked UFIE keys (`2018-01`..`2021-08`) decrypt `1100`/`1300`. `zv300.cfg.sig` (`3,360 B`) remains plaintext XML with `antirollback="0"`, `enforce="0"`, and `md5_unsign` (`db240754...` for `1100`, `c98c86ef...` for `1300`). Live N3 stock `dji_fw_verify` + fw_verify TA produced verified plaintext OTA ZIPs on 2026-12-24: `1100` 223,250,405 B / MD5 `db2407541af51501c5704a9d31290174`, `1300` 295,949,302 B / MD5 `c98c86efdfee4925e632cef4846cabaa`; see [`on-device-fw-verify-oracle.md`](on-device-fw-verify-oracle.md) and [plaintext trees](../firmware/zv300-1100-1300-plaintext.md). |
| Sparrow2 radio blobs (`ap/cp/dsp/l1c/scp.img`, `bootarea` bootloader) | `TBIE` / `TKIE` / `FCIE` (`STUE`/`UFIE`) | **Encrypted** (per-file random `0x38` nonce, 16-byte CBC or CTR; **not ECB**) | Plaintext recovered live via Sparrow2 LK fastboot RAM staging (`findings/sdr/sparrow2-architecture.md`). Offline `0x180` auth block does not match RSA-1024/2048 PKCS#1 against bootarea moduli. |
| Sparrow2 `pwr/amt/ipc/nvram/share_info` | `SDRH` v1.3 | **Plaintext** | Dual XOR checksums (`sparrow2-architecture.md` §2). |
| Bootchain 864-byte header blob (`boot0`) | Custom `0x60` header + `701 B` body | **Encrypted** | 68 offline AES-ECB/CBC combinations across 14 published keys yielded 0 structure hits; likely wrapped with family TEE material. |

- **Sparrow2 offline blob stability:** An earlier offline archive check found identical plaintext checksums (`0x98` in `IM*H` v2) across several pre-1000 ZV300 releases, with only the per-file nonce differing. Live LK dumps later showed N3 `1000` and `1300` share a distinct AP/L1C/L1C2 plaintext (byte-identical to each other, not to `0900`; [N3 SDR baseline §10](../sdr/n3-sdr-baseline.md#10-n3-1300-radio-plaintext-parity-bring-up-and-active-pwr-block-2026-12-25)), while the signed `1300` wrappers differ from `1000`. N3 `1100` plaintext exists in the decrypted OTA but its AP/L1C parity has not been live-dumped. The Sparrow2 bootloader also updates across releases.
- **On-device firmware-verification TA as a decrypt oracle:** the stock `dji_fw_verify` CLI talks to the device's TEE fw_verify TA, which verifies `PRAK` and unwraps `UFIE` (or other key family) before writing the plaintext chunk to `-o`. It is separate from recovery/flashing and can be used from root ADB to unlock official packages without flashing. Live G2 `2803` and all 15 `2805` outputs, plus live N3 `1100`/`1300` outputs, are in [`on-device-fw-verify-oracle.md`](on-device-fw-verify-oracle.md); the resulting N3 tree deltas are in [`zv300-1100-1300-plaintext.md`](../firmware/zv300-1100-1300-plaintext.md).

---

## 2. Flight Record (`flight_record/*.txt`) & Credentials (Static RE)

- **`flight_record/*.txt` container (solved statically 2026-11-29):** Standard DJI flight log **v14** (`details` + per-record XOR cipher layer); decodable offline using recovered header/record framing. Raw flight logs must never be committed.
- **`dji_ftpd` & credentials:** `dji_ftpd` enforces an auth gate requiring `/etc/ftp.conf` (absent on retail N3 stock `/etc/`, though session credentials appear in DUML log-info flows).
- **App key / whitebox store:** Whitebox credential tables in DJI Fly / Assistant 2 were analyzed statically; no unauthenticated `open_api` key exists without an account/login flow.
