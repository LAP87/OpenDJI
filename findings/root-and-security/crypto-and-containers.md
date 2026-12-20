# Container Encryption (`IM*H` v2 / `UFIE`), Flight Logs & Credentials

Summary of static and cryptographic findings across firmware containers, keys, flight records, and service credentials.

---

## 1. Firmware Container Encryption (`IM*H` v2)

| Component / Version | `enc_key` / Slot | Payload State | Notes |
|---|---|---|---|
| ZV300 `0112`–`1000` system modules (`2805`) | *(empty)* / `PRAK` | **Plaintext ZIP** (`system.new.dat.br`) | Unpackable offline with `dji_imah_fwsig -u -f` (`PRAK` RSA-3072 signature key > 2021-09 is private; 12 PRAK-2021-09 PSS/PKCS1v1.5 combos 0/12). |
| ZV300 **`1100` & `1300`** system modules (`2805`) | **`UFIE`** | **Encrypted** (entropy `8.00`) | None of the 6 leaked UFIE keys (`2018-01`..`2021-08`) decrypt `1100`/`1300`. `zv300.cfg.sig` (`3,360 B`) remains plaintext XML with `antirollback="0"`, `enforce="0"`, and `md5_unsign` (`db240754...` for `1100`, `c98c86ef...` for `1300`). |
| Sparrow2 radio blobs (`ap/cp/dsp/l1c/scp.img`, radio `bootarea` bootloader) | `TBIE` / `TKIE` / `FCIE` (`STUE`/`UFIE`) | **Encrypted** (`IM*H` v2: per-file 16-byte `scram_key` AES-ECB-wrapped, payload AES-128-CTR with zero nonce and one continuous counter; 32 B padding) | G3-lineage radio containers decrypted offline with the local donor G3-generation key (all G3 variants and 60/60 1600 images verified against `plain_cksum`); six public o-gs `TBIE` keys fail G3/N3-generation radio; live Sparrow2 LK fastboot RAM staging was the earlier N3/live path (`findings/sdr/sparrow2-architecture.md`). Radio `bootarea.img` has a custom `0x400` head + `IM*H` at `+0x400`; its keyed payload/inner layer remains blocked. See [`../sdr/sparrow2-container-encryption.md`](../sdr/sparrow2-container-encryption.md). |
| Sparrow2 `pwr/amt/ipc/nvram/share_info` | `SDRH` v1.3 | **Plaintext** | Dual XOR checksums (`sparrow2-architecture.md` §2). |
| G3 SoC containers (`normal`/`tos`/`scp`/`bootarea`) | `PRAK` / `TBIE` (SoC-generation key; `bootarea` double layer) | **Encrypted** inner payloads | Headers/chunk tables parsed and keyless `encr_cksum` verified; six public `TBIE` keys fail `plain_cksum`; blocked on SoC-fused/TEE/OTP key material, not missing parsing (`../firmware/zv902-blockers-closeout.md`). |
| G3/N3 TEE TAs (`djita`/`teeta`) and DSPF (`DIMG`/`dspimage`) | `PRAK` / `TBIE` (same SoC-generation key) | **Encrypted** `TZTA`/`DIMG` inner payloads | Metadata/chunk tables parsed and keyless `encr_cksum` verified; prior 320-candidate search 0/1,280; `teeta` keyrepo TA stores its pack in TEE_UNRD/RPMB and no keyrepo image exists offline (`../firmware/zv902-blockers-closeout.md`). |
| Bootchain 864-byte header blob (`boot0`) | Custom `0x60` header + `701 B` body | **Encrypted** | 68 offline AES-ECB/CBC combinations across 14 published keys yielded 0 structure hits; likely wrapped with family TEE material. |

- **Sparrow2 offline blob stability:** Across all 8 archived ZV300 releases (`0112`–`1000`), the 5 radio images (`ap/cp/dsp/l1c/scp`) have **identical plaintext checksums** (`0x98` in `IM*H` v2) — only the per-file nonce differs. Only the Sparrow2 bootloader updates across releases (`0300+`).

---

## 2. Flight Record (`flight_record/*.txt`) & Credentials (Static RE)

- **`flight_record/*.txt` container (solved statically 2026-11-29):** Standard DJI flight log **v14** (`details` + per-record XOR cipher layer); decodable offline using recovered header/record framing. Raw flight logs must never be committed.
- **`dji_ftpd` & credentials:** `dji_ftpd` enforces an auth gate requiring `/etc/ftp.conf` (absent on retail N3 stock `/etc/`, though session credentials appear in DUML log-info flows).
- **App key / whitebox store:** Whitebox credential tables in DJI Fly / Assistant 2 were analyzed statically; no unauthenticated `open_api` key exists without an account/login flow.
