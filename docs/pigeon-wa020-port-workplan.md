# Workplan — portering av `WA020` (Neo 2) till Goggles 2 / Pigeon

**Datum:** 2027-01-02  
**Status:** plan / offline förstudie först; ingen hårdvara eller RF har använts för detta dokument.  
**Mål:** få Goggles 2 (`ZV900`, Pigeon) att känna igen, para och styra DJI Neo 2 (`WA020`) med samma nivå av evidens och säkerhetsgrindar som N3/G3-spåret.

Detta är **inte** RC Bridge (G3/N3 nRF52810 `1403`) och inte `odji-fpv-rc3-spoofer` i sig: G2 använder Pigeon-arkitekturen (`2ca3:5002`) med ett annat radio-/CP-stack än Sparrow2 (`2ca3:1020`). Planen nedan är därför uppdelad i en obligatorisk offline-/statisk fas, en repack-/prototypfas och därefter owner-gated hårdvaruverifiering.

---

## 1. Känd utgångspunkt (verifierad i lokala artefakter)

### 1.1 G2 `01.15.0000` / `10.00.81.98` / build `39158` saknar `WA020`

Lokal plaintext: `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/`.

- `/system/etc/dji.json` → `sdrs_agent_service.configuration.multi_type_compatibility.multi_type_list`:
  - `multi_type_default: "wm169"`, `switch_ap_mask: 0`.
  - `firmware_path`: `multi_default: /vendor/modem_firmware/pigeon/`, `nvram_default: /cali/sdr/nvram/`, `multi_firware: /vendor/modem_firmware/`, `nvram_firmware: /cali/sdr/`.
  - `support_type` har **14 poster**: `wm170`, `wm260`, `wm162`, `wm169`, `wm169_unit`, `wm150_unit`, `universal`, `wm2605`, `wm261`, `wa233`, `wa140`, `wa520`, `za530_pro`, `za530_lite`.
  - **Ingen `wa020`/Neo 2-post.**
- `/vendor/modem_firmware/` innehåller 15 kataloger: `pigeon`, `pigeon_universal`, `pigeon_wa140`, `pigeon_wa233`, `pigeon_wa520`, `pigeon_wm150_unit`, `pigeon_wm162`, `pigeon_wm169`, `pigeon_wm169_unit`, `pigeon_wm170`, `pigeon_wm260`, `pigeon_wm2605`, `pigeon_wm261`, `pigeon_za530`, `pigeon_za530_lite`.
  - **Ingen `pigeon_wa020`.**

### 1.2 G2:s befintliga O4-variant (referens, inte Neo 2)

- `pigeon_za530/`:
  - `cp.img` = 6,318,496 B, `IM*H v2 auth=PRAK enc=TBIE`, 8 chunkar:
    `RTOS` 0x003a4728 @ `0x10020000`, `M0IM` 0x17e0 @ `0x0fffc000`,
    `X164` 0xf5fe0 @ `0x12804000`, `X450` 0xe2bc0 @ `0x12a04000`,
    `X451` 0x75be0 @ `0x12c04000`, `SHRI` 0x38 @ `0xfffc2000`,
    `PHYS` 0x2000 @ `0x0bbd6000`, `RFNV` 0x10000 @ `0x0bb66000`.
  - SHA-256 `d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b`; `cp_info.txt` pekar på `glass_for_za530` (release 2025-02-12).
  - `rta7_nvram_r2.bin` 2,096 B SHA-256 `8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c`.
- `pigeon_za530_lite/`:
  - **innehåller ingen `cp.img`** — endast `cp_info.txt` (pekar överraskande på `glass_for_wa520`, 2023-01-06) och `rta7_nvram_r2.bin` (SHA-256 `0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec`).
  - G2:s `dji.json` skickar `za530_lite` till `firmware_fold: pigeon_za530` (samma CP som O4 Pro) + `nvram_fold: nvram_za530_lite` och extra `firmware_nvram: pigeon_za530_lite`.
  - `pigeon_za530` vs `pigeon_za530_lite` NVRAM skiljer på byte offset `0x16f` (flagga 0 vs 1) samt 2-byte CRC vid `0x81e–0x81f`.

### 1.3 G3/N3 Sparrow2 `wa020` (referens för vad som ska portas)

Källor:
- G3 `01.00.1600`: `/home/lenny/.opendji-safe/g3-1600-full/full/vendor/modem_firmware/sparrow2/{wa020,za530_lite,za530_pro}/`
- N3 `01.00.1300`: `/home/lenny/.opendji-safe/zv300/live-1300-20270101/vendor/modem_firmware/sparrow2/`
- N3 `01.00.1500`: `/home/lenny/.opendji-safe/zv300/live-1500-20261231/vendor/modem_firmware/sparrow2/`
- Dekrypterade träd: `/home/lenny/.opendji-safe/decrypted-all/{zv902-wa020,zv902-za530_lite,n3arch-wa020,fw1000-wa020}/`

`dji.json`-posten i G3 1600 och N3 1300/1500:

```json
{"drone_type": 124, "sdr_id": 158, "drone_name": "wa020",
 "firmware_fold": "wa020", "nvram_fold": "nvram_wa020"}
```

G3 1600, filstorlekar och hash-prefix:

| Fil | `wa020` | `za530_lite` | Kommentar |
|---|---:|---:|---|
| `ap.img` | 315,232 (`b7fae0fbbfcb9992…`) | 317,344 (`499e998e3620daef…`) | olika |
| `cp.img` | 472,704 (`795afaacccacf762…`) | 509,312 (`a51b5095dea68ff9…`) | **olika** |
| `cp_nvram.bin` | 1,120 (`04993c92ed3cc537…`) | 1,120 (`04993c92ed3cc537…`) | **identisk** |
| `dsp.img` | 254,976 (`1e70c2f348b36bef…`) | 255,648 (`196be2753f95eee9…`) | olika |
| `ipc.bin` | 608 (`0db397dbf8c80a1a…`) | 608 (`48062f16d7ca416c…`) | olika |
| `l1c.img` | 625,632 (`01f6fc88c810c767…`) | 644,736 (`a8a8a2e369b0cc9b…`) | olika |
| `pwr.bin` | 123,248 (`014516e6facce888…`) | 123,248 (`e23b9980a5d4d701…`) | olika payload (regulatorisk grupp) |
| `rf_nvram.bin` | 10,336 (`c9e59a112d25eec6…`) | 10,336 (`c9e59a112d25eec6…`) | **identisk** |
| `scp.img` | 58,176 (`8fe792cc15398199…`) | 46,816 (`3c6ed317fc318ee9…`) | olika på G3; N3 `wa020` har 46,816 |
| `share_info.bin` | 80 (`15b4f6d6b296a86d…`) | 80 (`15b4f6d6b296a86d…`) | identisk |

Dekrypterade G3 `wa020`-chunks (för funktionsdiff):
- `ap_BLLK` 314,600 B; `cp_BLLK` 448,368 B; `cp_CP2` 23,660 B; `dsp_BLLK` 254,368 B; `l1c_BLLK` 308,600 B; `l1c_L1C2` 316,364 B; `scp_BLM0` 57,552 B.
- N3 `wa020` (fw1000/1300) har `ap_BLLK` 314,636; `cp_BLLK` 448,368; `cp_CP2` 23,660; `dsp_BLLK` 254,368; `l1c_BLLK` 309,120; `l1c_L1C2` 318,248; `scp_BLM0` 46,188.
- Slutsats: `wa020` skiljer sig från `za530_lite` i AP/CP(+CP2)/DSP/L1C(+L1C2)/ipc/pwr, medan `cp_nvram`/`rf_nvram` är identiska. Det är **inte** bara en `dji.json`-rad — CP/L1C/DSP/AP-logiken är versionsspecifik och måste analyseras.

### 1.4 Pigeon vs Sparrow2 — varför man inte kan kopiera containers rakt av

- G2 Pigeon är en separat ARMv7 Linux/RTOS-radio (`2ca3:5002`) med `cp.img` = Pigeon P1 RTOS + M0IM + CEVA-X DSP-bilder (`X164/X450/X451`) + PHYS/RFNV.
- G3/N3 Sparrow2 är en annan radio (`2ca3:1020`) med AP (Cortex-M7), CP/CP2 (M-profile), L1C/L1C2, DSP, SCP.
- Pigeon CP laddas via G2:s `dji.json` `bootctrl`/`brload`/`fastboot`-flöde (`modem-package = cp.img`) och `modem-rta7_nvram`, `modem-rf_nvram`, `modem-package`, `modem-normal`; se `findings/sdr/pigeon-zv900-architecture.md`.
- Därför måste arbetet avgöra: kan G2:s befintliga `pigeon_za530` CP/RFNV/PHYS patcheras till WA020-beteende, eller krävs en riktig Pigeon-WA020-implementation (ny CP/DSP/L1C-motsvarighet)? Det är **Go/No-Go-frågan i fas 0**.

---

## 2. Arbetsströmmar

### W0 — Reproducerbar artefakt- och hashinventering (offline)

**Mål:** en maskinläsbar matris över alla relevanta varianter så alla senare påståenden kan verifieras.

1. Skriv ett litet offline-script (t.ex. `tools/pigeon/wa020_inventory.py`) som för varje rot listar:
   - relativa filnamn, storlek, SHA-256, `cp_info.txt`, `dji.json`-posten, och om filen är en IM*H-container;
   - Pigeon `pigeon_za530`, `pigeon_za530_lite`, `pigeon_wa520`, `pigeon_wm169_unit`;
   - Sparrow2 G3 1600 + N3 1300/1500 `wa020`, `za530_lite`, `za530_pro`, `wa520`.
2. Verifiera container-metadata med `tools/pigeon/pigeon_unpack.py list` och Sparrow2-verktygen; spara rapport under t.ex. `/tmp/opencode/wa020-analysis/` (inte stora vendor-binar i repo).
3. Dokumentera alla skillnader mellan G2 `pigeon_za530`/`pigeon_za530_lite`-NVRAM och motsvarande Sparrow2 `wa020`/`za530_lite`-NVRAM (inklusive `cp_nvram.bin`, `rf_nvram.bin`, `rta7_nvram_r2.bin`).
4. **Output:** `wa020_inventory.json`, kort markdown-tabell + alla hashvärden. **Gate:** inget påstående om filer utan hash/storlek.

### W1 — Skillnad `sparrow_wa020` vs `sparrow_za530_lite` (offline statisk RE)

**Mål:** definiera exakt vad WA020 är i Sparrow2 så att Pigeon-porten vet vad som måste återskapas.

1. Jämför chunk-för-chunk i G3 1600 och N3 1300/1500:
   - **AP**: strings, produktnamn, `drone_type` 124/`sdr_id` 0x9e, `WA020`-referenser, `multi_type`/pairing/role-kod, `pwr`/regulatory och `ssfn`/GFSK-glue.
   - **CP/CP2**: `drone_type`/`sdr_id`-tabeller, `rrm_pwr_table`, `u16_dl_freq_sel_nf`, bandtabeller, pairing-state, GFSK-stick/status-meddelanden, `ipc`/`local_cmd`-skillnader.
   - **L1C/L1C2**: bandtabell, TXDFE/RXDFE-parametrar, kanalplan, skiljer sig WA020 från `za530_lite` i PHY? Om ja: Pigeon måste ha motsvarande PHY-ändring; om nej: fokusera CP/AP/ID.
   - **DSP**: CEVA-X skillnader (använd befintlig `tools/dsp`/`findings/sdr/sparrow2-dsp-vs-pigeon-ceva.md`); jämför `wa020`-DSP mot `za530_lite` och mot Pigeon `pigeon_za530/X164` om möjligt.
   - **SCP**: `wa020` G3 har 57,552 vs N3 46,188; avgör om N3-varianten är den relevanta basen.
   - **pwr.bin**: vilken regulatorisk/effektgrupp `wa020` använder jämfört med `za530_lite`; om Neo 2 kräver annan TX-power/region.
2. Använd Ghidra 12.2 (finns lokalt; `tools/ghidra/README.md`) på `wa020`- och `za530_lite`-binärer och jämför funktionshashar/strings; leta särskilt efter:
   - `WA020`, `wa020`, `0x9e`/`158`, `drone_type 124`, `neo2` (case-insensitive),
   - `pigeon_current_type`, `multi_type_compatibility`, `support_type`,
   - `pair`, `rrc`/`lrrc`, `gfsK`, `s13`/`S13`, `0x0102`, `0x0605`.
3. **Output:** `wa020-delta-report.md` med:
   - lista över exakt vilka chunks/funktioner/strängar som är WA020-specifika;
   - bedömning: räcker ID/kompatibilitetspatch på Pigeon, eller krävs port av CP/L1C/DSP/AP?
   - **Gate G1 (Go/No-Go):** om Sparrow2-wa020 kräver helt annan PHY/CP-arkitektur än Pigeon och ingen rimlig översättningsväg finns, stoppa och rapportera “kräver ny Pigeon-radio-implementation”. Fortsätt inte till hårdvara på gissning.

### W2 — Pigeon-sidan: `pigeon_za530` vs `pigeon_wm169_unit` / `pigeon_wa520` och host/service-flöde

**Mål:** förstå hur G2 väljer Pigeon-variant och var WA020 skulle kopplas in.

1. Dekryptera/inspektera `pigeon_za530/cp.img` (och `pigeon_wm169_unit`, `pigeon_wa520`) med befintlig Pigeon-tooling; kartlägg:
   - `RTOS` (P1 ARM): modell-/produktval, `drone_type`/`sdr_id`, `pigeon_current_type`, radio-state/paring, video/codec/capability, GFSK/RC-kanal.
   - `M0IM`, `X164`, `X450`, `X451`, `PHYS`, `RFNV`: vilka delar är variant-/drone-specifika vs gemensamma.
   - `pigeon_za530` cp_info/release-path `glass_for_za530` (2025-02-12) vs `pigeon_za530_lite` `glass_for_wa520` (2023-01-06) — verifiera om `pigeon_za530_lite` bara är en NVRAM-alias och varför dess `cp_info` pekar på wa520.
2. Inspektera G2:s host-sidor (01.15 plaintext):
   - `/system/bin/dji_sdrs_agent`, `dji_hdvt_gnd`, `dji_glasses`, `libwlm.so`, `libapp_util.so`.
   - Sök efter `multi_type_compatibility`, `support_type`, `firmware_fold`, `nvram_fold`, `firmware_nvram`, `sa_switch_multi_firmware`, `sa_update_multi_drone_type`, `pigeon_current_type`.
   - Avgör om host-koden har en **hårdkodad whitelist** (t.ex. bara kända `drone_type`/`wm*`/`za530*`) eller om den läser `dji.json` dynamiskt. Det avgör om en `dji.json`-post räcker eller om en host-hook/patcher krävs.
3. Bestäm exakt directory-/fil-layout som en ny post behöver:
   - sannolikt `/vendor/modem_firmware/pigeon_wa020/{cp.img,cp_info.txt,rta7_nvram_r2.bin}`,
   - NVRAM under `/cali/sdr/nvram/nvram_wa020` eller motsvarande; verifiera hur `pigeon_za530_lite`/`firmware_nvram` faktiskt resolvas (read-only `strace`/logg eller statisk kod).
4. **Output:** `g2-pigeon-selection-report.md` med exakt föreslagen `dji.json`-post, nödvändiga filer och eventuella host-hooks/overlays. **Gate:** verifiera att en overlay/hook är reversibel och inte kräver signerad OTA.

### W3 — Repack-/prototypbygge (offline)

**Mål:** skapa en första testbar `pigeon_wa020`-kandidat och en `dji.json`-patch, utan att röra hårdvara.

1. **Kandidat A — minimal patch av `pigeon_za530`:**
   - Byt de WA020-relevanta ID/fälten i Pigeon `RTOS`/`PHYS`/`RFNV` enligt W1/W2 (endast det som är evidensbaserat; flagga resten som HYPOTHESIS).
   - Behåll Pigeon `za530`-arkitektur om W1 visar att PHY/CP är kompatibel; annars gå till Kandidat B.
2. **Kandidat B — port av Sparrow2-wa020-logik till Pigeon:**
   - Endast om W1 visar att funktionalitet saknas i Pigeon `za530`. Kartlägg vilka funktioner i Sparrow2 `wa020` CP/L1C/DSP som har motsvarighet i Pigeon RTOS/M0IM/CEVA; portning kräver sannolikt:
     - `drone_type 124`/`sdr_id 0x9e`-tabeller och pairing/role-hantering,
     - ev. CP/L1C PHY-parametrar/bandtabeller,
     - ev. `pwr.bin`-grupp för WA020.
   - Detta är en större forskningsinsats; dokumentera varje del som STATIC/HYPOTHESIS.
3. **Kandidat C — testa oförändrad `pigeon_za530` + endast `dji.json`-post** (om W2 visar att host accepterar posten): bra som första snabb bench-test för att se om Neo 2 ens upptäcks; förvänta dig låg sannolikhet för full länk.
4. Repacka `pigeon_wa020/cp.img` med Pigeon-verktygen (`tools/pigeon/pigeon_unpack.py`, `pigeon_repack.py`/motsvarande) och verifiera:
   - `IM*H`-header, PRAK/TBIE, `plain_cksum`, `encr_cksum`/SHA;
   - oförändrade stock-filer i en diff;
   - att `cp_info.txt` får rimlig release-path/hash;
   - att `cp_nvram`/`rf_nvram`/`rta7_nvram_r2.bin`-varianterna är korrekta (jämför G2 `pigeon_za530` vs `pigeon_za530_lite` och Sparrow2 `wa020` vs `za530_lite`).
5. Skapa en **offline test-/manifestfil** med hashar för alla genererade artefakter och en återställningsplan (stock `dji.json`, stock `pigeon_za530`, ev. stock `pigeon_wa020`-frånvaro).
6. **Output:** `pigeon_wa020`-kandidat + `dji.json`-diff + `manifest.json` + offline verifieringslogg. **Gate G2:** alla checksummor verifierade offline; ingen hårdvara ännu.

### W4 — Rootad G2: baseline, backup och säkerhetsgrindar (owner-gated)

**Först när W0–W3 har en kandidat och ägaren gett explicit tillstånd:**

1. **Baseline:** verifiera G2 `ro.product.device == e3t_zv900`, build `01.15.0000` / `39158` (eller aktuell enhet), root-ADB via känd GxVRX/`/data/enable_uvc`-väg; spara:
   - `/system/etc/dji.json`, `/vendor/modem_firmware/pigeon/*`, `/cali/sdr/nvram/*`,
   - `dji_sdrs_agent`/`dji_hdvt_gnd`/Pigeon-loggar, `getprop`, `us_uav.db`, aktuella partitioner.
2. **Full backup och recovery:** säkerställ officiell Assistant 2-recovery för G2 (`01.12.0000`/`01.15.0000` fungerar enligt `findings/firmware/zv900-firmware-matrix.md`) samt lokal backup av alla filer som ska ändras. Ingen OTA/antirollback-överskridning; ingen eMMC/bootloader-skrivning.
3. **Passiv felanalys:** med Neo 2 påslagen men utan att ändra G2, logga vad som händer när G2 försöker upptäcka/para Neo 2: vilken stage faller (ingen target, `dji.json`-avvisning, Pigeon-CP-svar, pairing). Det ger baseline för vad `wa020`-porten måste ändra.
4. **Ändringsmetod:** välj minst invasiv metod:
   - föredra overlay/LD_PRELOAD-hook eller Tinkerglass G2-mod (om befintlig G2-gren stöder det) framför att skriva `/system`;
   - om `/vendor`/`/cali` måste ändras: dokumentera varje fil, återställning och verifiera att stock-`/vendor` kan återställas byte-exakt.
5. **Gate G3:** backup verifierad + recovery testad/planerad; först därefter ändra något.

### W5 — Prototyp-test på G2 med Neo 2 (props off, owner-gated)

1. Installera kandidat `pigeon_wa020` + `dji.json`-post (eller overlay); starta om Pigeon/radio enligt G2:s bootctl-flöde; kontrollera att G2 väljer `pigeon_wa020` och inte faller tillbaka/tappar stock.
2. Testa med Neo 2 påslagen, **props av, motorer blockeras/inert**, aircraft i säkert läge:
   - syns Neo 2 i G2 UI?
   - genomför pairing (endast användarinitierad, med backup);
   - får G2 video/länk? Logga `system.log`, Pigeon-loggar, `dji_sdrs_agent`, `wl_mgr`/`dji_hdvt_gnd`.
3. Om länk fungerar: verifiera vilken styrväg G2 Pigeon använder. G2 är inte Sparrow2; **anta inte** att N3/G3:s `0x0e00`-HIGH_TRA-väg fungerar. Kartlägg G2:s Pigeon RC/air-relay och testa med `odji-fpv-rc3-spoofer`-target `neo2_g2` (fw `01.15`, `identity.offset=0x114`, `updateRCProductType`/`pushRCInfo`) eller annan verifierad RC-källa:
   - identitet/UI/Manual-gate,
   - Normal/Sport/Manual-bytes,
   - arm/start/stop/C1/C2/record, gimbal,
   - failsafe/länkförlust.
4. **Gate G4:** Neo 2 syns/paras/länkar på G2 och video fungerar. **Gate G5:** styrning/Manual fungerar props-off med säker neutral/failsafe; först därefter cage-flygning med explicit ägarbeslut. Inget flight-anspråk förrän fullständig verifiering.
5. **Rollback:** återställ stock `dji.json`, ta bort `pigeon_wa020`, verifiera stock G2 + O4/O3 oförändrat; dokumentera.

---

## 3. Decision tree / stoppkriterier

1. **Om W1 visar att Sparrow2 `wa020` skiljer sig i CP/L1C/DSP på ett sätt som saknar motsvarighet i Pigeon `za530`:**
   - stoppa “minimal patch”-spåret;
   - rapportera omfattning: vilka funktioner/PHY-block som måste portas; uppskatta om det är rimligt eller kräver ny Pigeon-radio-implementation.
2. **Om W2 visar att G2 host har hårdkodad whitelist utan `wa020`:**
   - lägg till host-hook/overlay (W3) eller stoppa om det kräver signerad `/system`-ändring som inte är säker/reversibel.
3. **Om Kandidat C (oförändrad Pigeon + endast `dji.json`) får Neo 2 att åtminstone upptäckas/länka:** dokumentera vilka funktioner som faktiskt saknas; prioritera minsta patch.
4. **Om pairing/länk fungerar men styrning inte gör det:** separera WA020-porten (video/länk) från RC-spoof/air-relay-spåret; uppdatera `odji-fpv-rc3-spoofer` `neo2_g2`-target och dokumentera G2-specifik air-väg.
5. **Om hårdvara inte kan återställas säkert:** stoppa alltid före flash/CP-byte; G2:s officiella Assistant 2-recovery är nödvändig försäkring.

---

## 4. Risker och säkerhetsgrindar

- **Arkitekturrisk (hög):** Pigeon och Sparrow2 är olika radio-plattformar; `wa020`-containrar kan inte kopieras rakt av. Felaktig CP/DSP/RFNV kan göra radion obootbar.
- **Ingen publik `pigeon_wa020`:** om ingen sådan finns måste den byggas/portas från G2 Pigeon-kod + G3/N3 `wa020`-logik; räkna med forskningsinsats.
- **Signering/repack:** Pigeon `cp.img` är `IM*H v2 PRAK/TBIE`; repack måste bevara checksummor och accepteras av G2:s bootloader. Testa alltid offline `pigeon_unpack.py` och checksum-verifiering först.
- **Firmware-uppdateringar:** G2 `01.15`-uppdateringar kan skriva över `dji.json`/`/vendor`/NVRAM; dokumentera ominstallation och stock-restore.
- **RC/air-väg:** G2 Pigeon är inte Sparrow2; `0x0e00`-antagandet gäller inte automatiskt. `odji-fpv-rc3-spoofer` `neo2_g2` är idag experimentell/open; air/Manual/länk är overifierad.
- **Säkerhet:** inga flygtester; props av, motorer säkrade, fysisk batteribrytare, ingen RF- eller pairing-ändring utan owner-gate, inga eMMC/bootloader/OTP-skrivningar.
- **Etik/lag:** endast egen hårdvara; respektera CE/FCC/regulatoriska RF-regler; ingen spridning av vendor-binärer/nycklar i repot.

---

## 5. Leverabler och Definition of Done

| # | Leverabel | Kriterium |
|---|---|---|
| D0 | `wa020_inventory.json` + hash-tabell | Alla G2/G3/N3-varianter inventerade; inga ostyrkta filpåståenden |
| D1 | `wa020-delta-report.md` | Exakta CP/AP/L1C/DSP/SCP/pwr/NVRAM-skillnader mellan Sparrow2 `wa020` och `za530_lite`, samt Go/No-Go för Pigeon-port |
| D2 | `g2-pigeon-selection-report.md` | Exakt `dji.json`-post, directory-layout, host-hook/whitelist-analys |
| D3 | `pigeon_wa020`-kandidat + manifest | Offline-repack verifierad (hashes/checksums); stock-diff; återställningsplan |
| D4 | Rootad G2-baselinerapport | Backup + recovery + passiv Neo 2-felfaslogg |
| D5 | Bench-rapport props-off | Neo 2 synlig/paras/länkar på G2; video och styrväg testad; kända fel listade |
| D6 | Uppdaterade findings | `findings/sdr/pigeon-wa020.md` (eller motsvarande) + länk från `findings/sdr/README.md`; etiketter LIVE/STATIC/HYPOTHESIS |

---

## 6. Lokala referenser för agenten

- `findings/sdr/pigeon-zv900-architecture.md` — Pigeon boot, `dji.json` bootctl, `cp.img`-chunks, `tools/pigeon/`.
- `findings/sdr/pigeon-o3-vs-o4-firmware.md` — G2 Pigeon-varianttabell, `pigeon_za530` vs `pigeon_wm169_unit`/`pigeon_wa520`, `switch_ap_mask: 0`.
- `findings/sdr/sparrow2-firmware-map.md` — Sparrow2-arkitektur och varianter.
- `findings/firmware/zv902-1600-radio.md` — G3 1600 radio-varianters hashar/equivalence.
- `findings/sdr/sparrow2-container-encryption.md` — IM*H/TBIE-format och verifiering.
- `findings/sdr/sparrow2-dsp-vs-pigeon-ceva.md` — Sparrow2 vs Pigeon CEVA-DSP-jämförelse.
- `findings/o4/o4plus-avata360-g3-binding.md` — G3 `multi_type_compatibility`-tabell (`wa020`, `drone_type 124`, `sdr_id 0x9e`, Neo 2 `product_type 140`).
- `findings/firmware/zv900-firmware-matrix.md` — G2 firmwarematris, `01.15.0000` och Assistant 2-recovery.
- `findings/sdr/gfsk-1403-nrf52810-re.md` — `1403`/nRF52810 (G3/N3; påminnelse att G2 är Pigeon och inte samma modul).
- `odji-fpv-rc3-spoofer` (lokal `/home/lenny/Projekt/odji-fpv-rc3-spoofer`) — `targets/neo2_g2.conf` (fw `01.15`, offset `0x114`, `updateRCProductType` + `pushRCInfo`; idag experimentell/open).
- Lokala artefakter:
  - G2: `/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2/`
  - G3 1600: `/home/lenny/.opendji-safe/g3-1600-full/full/vendor/modem_firmware/sparrow2/`
  - N3 1300/1500: `/home/lenny/.opendji-safe/zv300/live-1300-20270101/vendor/modem_firmware/sparrow2/`, `/home/lenny/.opendji-safe/zv300/live-1500-20261231/vendor/modem_firmware/sparrow2/`
  - Dekrypterade: `/home/lenny/.opendji-safe/decrypted-all/{zv902-wa020,n3arch-wa020,fw1000-wa020}/`

---

## 7. Första 5 konkreta steg för agenten

1. Kör W0-inventeringen och spara hashat matris för `pigeon_za530`, `pigeon_za530_lite`, `pigeon_wa520`, `pigeon_wm169_unit` och Sparrow2 `wa020`/`za530_lite`/`za530_pro` (G3 1600 + N3 1300/1500).
2. Dekryptera `pigeon_za530/cp.img` och jämför dess RTOS/M0IM/X164/X450/X451/PHYS/RFNV mot `pigeon_wa520`/`pigeon_wm169_unit`; leta efter `WA020`/`wa020`/`0x9e`/`124`/`drone_name`/`pigeon_current_type`.
3. Gör funktions-/strängdiff mellom Sparrow2 `wa020` och `za530_lite` (AP, CP/CP2, L1C/L1C2, DSP, SCP, ipc, pwr) och skriv `wa020-delta-report.md` med Go/No-Go.
4. Analysera G2:s `dji_sdrs_agent`/`dji_glasses`/`libwlm` kring `multi_type_compatibility`, `support_type`, `nvram_fold`/`firmware_nvram`, `sa_switch_multi_firmware` — avgör om ny `dji.json`-post räcker och exakt folder-layout.
5. Först därefter bygg Kandidat A/B offline (repack + manifest) enligt W3; inget hårdvaruarbete förrän G0–G2 är passerade och ägaren gett explicit bench-tillstånd.
