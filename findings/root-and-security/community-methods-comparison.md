# Communityns persistent-root- och återställningsmetoder — Goggles 3 (ZV902) jämfört med våra fynd

**Status:** ⚠️ living document (v1, 2026-12-16) · **Metod:** statisk läsing av tre community-repon
(klonade/pullade under `references/repos/`, HEAD per 2026-12-16) mot våra egna fynd under
`findings/root-and-security/`. **Ingen ansluten hårdvara rördes** — inga DUML-utskick, inga adb-kommandon,
inga skrivningar till enhet. Committas inte; filen är endast för granskning.

**Källor (uppdaterade med `git pull`, alla "Redan à jour"):**

| Repo | HEAD | Mål | Firmware |
|---|---|---|---|
| `references/repos/morrob955/OpenGoggles` (Sluggy, MIT) | `938a80d` | G3 `e3t_zv902` | v01.00.1600 (build 38460); installer godtar inkremental `{38460, 32055}` (`installer.py:52`) |
| `references/repos/LeZed97/OpenG3` (LeZed97, AGPL-3.0) | `d2660cd` | G3 `e3t_zv902` | v01.00.1600 endast (SHA-pinnad `gps.default.so`, `install.rs:302`) |
| `references/repos/instant-picture/GogglesRoot-OpenDJI` (MIT) | `e8fb393` | G3 `e3t_zv902` | v01.00.1400 (build 32055) — **bygger om våra egna OpenDJI-artifacts** |

---

## 0. Sammanfattning

- OpenGoggles persistent root är **två oberoende lager**, båda verifierade i koden: (A) en
  **`upgrade_test` saved-command-trigger i `/cache`** som självåterarmerar sig vid varje boot, och
  (B) en **18-byte `DT_NEEDED`-patch av `/vendor/lib64/gps.default.so`** som laddar deras
  `/vendor/odji/b.so` i `dji_services`-domänen vid varje boot. Ingen av delarna överlever en OTA
  eller factory reset — av design (OTA "kan inte brickinga installationen, den tar bort den",
  GogglesRoot-README:91).
- OpenG3 gör persistent root med en **tredje variant av samma carrier**: en freestanding
  aarch64-`DT_INIT`-konstruktor injicerad i användarens egen `gps.default.so`, med sträng
  SHA-256-pinning, skrivskyddad destinations-allowlist och en flerlagers boot-watchdog.
- GogglesRoot-OpenDJI är en **omförpackning av våra artifacts** (byggda från `lap87/OpenDJI`
  2026-12-10 via `sdr/build.sh` + `mods/Makefile`) med OpenGoggles' rot-GUI — se §6 för den
  API-yta vi inte får bryta.
- **Största adopterbara vinsten för N3:** deras `upgrade_test` saved-command-mekanism korresponderar
  med vårt nyfunna `/system/etc/init/upgrade_test.rc` → `upgrade_test $(cat /data/upgrade_test_param)`
  + saved-commands i `/cache/upgrade_test/` (N3, nytt fynd 2026-12 — givet i uppgiftskontexten, ännu
  ej dokumenterat i `findings/`). Deras `gps.default.so`-carrier portar däremot **inte** till N3
  (verifierat i `n3-root-and-persistence.md:40-56`: N3 laddar aldrig `gps.default.so`).

---

## 1. Verifiering av uppgiftens påståenden

| Påstående | Verdict | Bevis |
|---|---|---|
| "OpenGoggles använder upgrade_test saved-command" | ✅ korrekt | `app/goggles_gui.py:42` (`ARMED_CMD = "/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test"`), armering i `root_worker` (`goggles_gui.py:493-503`), payload `app/persist.sh` |
| "…+ gps.default.so-patch" | ✅ korrekt (v1-installer, analog-stacken) | `analog_bundle/analg3n-src/installer/installer.py:69-71` (`OLD_NEEDED = b"libandroid_net.so\x00"` → `NEW_NEEDED = b"/vendor/odji/b.so\x00"`, `assert len == 18`), patch installerad i `run_install` (`installer.py:1084`), klippning `prepare_gps_hook` (`installer.py:876`) |
| "GogglesRoot-OpenDJI driver våra artifacts" | ✅ korrekt | README:6-8 ("analog stack is freshly compiled from the OpenDJI repository (as of 2026-12-10)"), README:110-115 (proveniens: hela stacken från `lap87/OpenDJI`), README:127-131 (rebuild från vårt repo), `app/analog_feature_odji.py:5-20` ("a port of OpenGoggles' analog_feature.py, retargeted … to a freshly built OpenDJI artifact set") |

Nyansering: i OpenGoggles' nuvarande paket är `upgrade_test`-triggern **rotlagret** (permissive-flip
+ UI-swap + bring-up vid boot) och `gps.default.so`-patchen **analog-stackens boot-hook**
(`b.so` → `odji_boot.sh`). `installer.py` (v1) refererar inte `upgrade_test` alls — de två lagren
installeras av olika knappar i GUI:t och rensas båda av unroot-svepet
(`app/analog_feature.py:354-362` räknar `/cache/upgrade_test/*` som rot-flödets filer).

---

## 2. Metodtabell (deras vs våra)

Legend: ✅ = implementerat/verifierat av respektive projekt · ⚠️ = partiellt/ov verifierat · ❌ = saknas/negas.

| Förmåga | OpenGoggles | OpenG3 | GogglesRoot-OpenDJI | OpenDJI (vårt) |
|---|---|---|---|---|
| **Session root — DUML-dörr** | `0x1B` / set `07` / id `64` (fallback-scan `60..6f`), payload `01`, framgång = USB-disconnect; `enable_adb.py` + `installer.py:337-384` | Identisk dörr, reimplementerad i Rust: `duml.rs:8,75-77` (`WMS=0x1B, CMDSET_WMS=0x07, ADB_ENABLE_CMD_ID=0x64`) | Samma (`app/enable_adb.py`, kopia av OpenGoggles') | ✅ Samma dörr: `tools/root/adb_enable.py` (toolya-arv, scan `0x60..0x6F`); verifierad live i `g3-root-and-comparison.md:3` (svar vid `0x60–0x64`, disconnect på `0x65`) |
| **Session root på N3** | ❌ (ej mål) | ❌ (ej mål) | ❌ (ej mål) | ✅ `19/31` `dji_blackbox`-RCE (fw 0900) + `0x54/0x30` md-upgrade (1000+); `tools/duml/exp_blackbox_rce.py` |
| **SELinux permissive** | ✅ guarded devmem `0x17B6648` → läs `32`, vid `0x01000100` skriv byte `0x17B6649=0x00` (`persist.sh:8-9`); alternativ: toolya (`installer.py:468-520`) | ✅ Samma teknik + **andra adressen `0x017E6888`** och struktursignatur-guard (`0x01000100`/`0x01000000`, offset +1) — `provision.rs:88-138` | ✅ identisk med OpenGoggles | ⚠️ vi har guard-mönstret i våra fynd men ingen shippad flip-rutin för G3 |
| **Persistent root A: `upgrade_test` saved-command** | ✅ `/cache/upgrade_test/{persist.sh,UP_INFO_BLK_UP_TEST_SAVED_CMD,upgrade_info}` + 8 s delayed self-rearm (`persist.sh:18-27`) | ❌ använder inte `/cache` alls | ✅ identisk mekanism (GUI-embedded `PERSIST_SH`, `goggles_gui.py:45+`) | ⚠️ **N3: samma primitiv nyfunnet** (`/system/etc/init/upgrade_test.rc` + `/data/upgrade_test_param` + `/cache/upgrade_test/`); G3: inte utprovad av oss |
| **Persistent root B: `gps.default.so`-carrier** | ✅ 18-byte `DT_NEEDED`-swap (`libandroid_net.so` → `/vendor/odji/b.so`), backup + MD5 + `chcon u:object_r:vendor_file:s0`, dlopen-preflight | ✅ `DT_INIT`-konstruktor (aarch64 raw-syscall-stub) + SHA-256-pinning av pristine OCH patchad fil | ❌ används inte (endast `/cache`-trigger) | ✅ vektorn verifierad på G3 fw 1400, byte-exakt 18-byte-fönster — **"not implemented here"** (`g3-root-and-comparison.md:58-61`); ❌ ingen N3-ekvivalent (`n3-root-and-persistence.md:40-56`) |
| **Överlever OTA** | ❌ `/cache` och `/vendor` rensas av OTA/factory reset — medvetet ("an OTA update cannot brick the install — it removes it", GogglesRoot-README:91; OpenGoggles-README: "A factory reset or firmware update wipes the installed files") | ❌ (DJI Assistant-reflash restaurerar `/vendor`; watchdog tar bort patchen vid fjärde misslyckade boot) | ❌ (samma formulering, README:91) | ❌ (vårt förhållningssätt dito: A/B OTA skriver om `vendor`/`vendor_2`, `lk-boot-and-slot-fallback.md:§3.3`) |
| **Reversibilitet** | ✅ uninstall-svep + 4-nivåers backup-restore inkl. bit-exakt 18-byte-invers (`installer.py:1165-1262`) | ✅ restore-GPS-först-sen-radera, SHA-verifierat (`install.rs:449-480`), kill-switch `/data/.openg3_disabled` | ✅ unroot + disarm + verify (port av OpenGoggles) | ✅ partition-nivå: `safe_restore.py` 9 gates; `/vendor`-nivå: policy i `SECURITY.md:5` |
| **Unbrick / recovery-sidor** | ✅ `--recover` (fastnad `acm,adb`-komposition → guidad power-cycle, `installer.py:1320-1387`), `--restore-backup` (4 källor), `--menu` (5 val) | ✅ boot-watchdog (self-disable efter `MAXFAIL=5` o-ackerade boots, grace-ack 45 s, crash-supervisor 5/120 s) + "DJI Assistant reflash är ultimat recovery" (`SAFETY.md`) | ⚠️ samma som OpenGoggles' rot-GUI; ingen egen unbrick-sida utöver README:s risktabell | ✅ `rescue-matrix.md` (12 fellägen) + `tools/rescue/n3_rescue.py` + `safe_restore.py` (backup/verify/restore/rehearse/selftest) |
| **Firmware-support** | G3 1600 (hook), installer godtar även 1400-inkremental | G3 1600 endast (SHA-pinning nekar allt annat) | G3 1400 endast (vår hook-build) | G3 1400 live-verifierad; N3 0900/1000/1100 profiler; G2/`zv900` recon |

---

## 3. Mekanismer i detalj (med filsökvägar/rader)

### 3.1 Session root — DUML-dörren

Alla tre (och vi) använder **samma dörr på G3**: DUML till target `0x1B` (WMS), cmd_set `0x07`,
cmd_id `0x64`, payload `01`, host `0x2A`, över USB `2ca3:0020` interface 4 (`ff/43/01`, EP OUT
`0x04` / IN `0x85`), efter ett init-handshake som väntar på `</dji>`.

- OpenGoggles: `app/enable_adb.py:24-30` (konstanter), `:66-79` (handshake-plan, 4 ramar + 24 poll-ramar), `:79-86` (cmd `07/64` payload `01`); scan-varianter `0x60..0x6f` i `installer.py:358-384`.
- OpenG3: `desktop/openg3-core/src/duml.rs:8` dokumenterar exakt samma tripel; `enable_adb` i `duml.rs:297+`.
- Vårt: `tools/root/adb_enable.py:5-12` — "grom-labs/toolya enables ADB (root) on Goggles 3 … cmd_id 0x64 … scans 0x60-0x6F", torrkörning default, `--send --yes` krävs.

**Slutsats:** ingen skillnad i dörr — skillnaden är wrapper-kvalitet (OpenGoggles scan + disconnect-detektion;
OpenG3 samma i Rust med testvektor `duml.rs:362`; vår har dry-run-default och krav på `--yes`).
På **N3** är dörren en annan (vår `19/31`-RCE, stängd av whitelist på fw 1000+, ersatt av `0x54/0x30`);
community-repon har ingen N3-session-root alls.

### 3.2 SELinux permissive

- OpenGoggles flip: `app/persist.sh:8-9` — läs `devmem 0x17B6648 32`; **endast** om värdet är `0x01000100` skrivs en byte `0x17B6649 = 0x00`. Session-scoped (RAM, nollställs vid reboot). Same poke i `app/analog_feature.py:263-271`.
- OpenG3 generaliserar: `provision.rs:87-89` — `SELINUX_STATE_ADDRS = &[0x017b_6648, 0x017e_6888]`, signature-guard godtar även `0x0100_0000`, enforce-byte på offset `+1`; kredit toolya (`NOTICE`). Detta är den mest robusta varianten vi sett (flera kernlar-byggen, läsbekräftad skrivning, `getenforce`-verifiering efteråt `provision.rs:118-138`).
- Verifiering mot våra fynd: `rescue-matrix.md` iron rules och `n3-root-and-persistence.md:44-46` (su:s0 vs dji_services-policy) — addresserna är kernel-build-specifika, så N3-portning kräver egen adressverifiering.

### 3.3 Persistent root A — `upgrade_test` saved-command (OpenGoggles / GogglesRoot-OpenDJI)

Exakta filer som skrivs, vart, och i vilken ordning (`goggles_gui.py` `root_worker`):

1. `/cache/upgrade_test/persist.sh` (pushad, `chmod 755` — `goggles_gui.py:478-485`).
2. `/cache/upgrade_test/upgrade_info` — taggfil: `upgrade_tag:client_saved_cmd_size\nvalue:0x<len>` (`goggles_gui.py:493-496`).
3. `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` — blockfil med det armade kommandot `"/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test"` (`goggles_gui.py:497-503`), därefter `sync`.

Bootflödet: lager-`upgrade_test`-binären läser tag + block, kör kommandot via `system()`, och
**tar bort blockfilen efteråt** — därför återarmerar `persist.sh` sig själv från en **föräldralös
bakgrundssubshell med `sleep 8`** (`persist.sh:18-27`; motiveringen som kommentar på rad 17-18:
"the loader rm's the block file AFTER system() returns"). Två detaljer värda att kopiera:

- **sh-prefixet är nödvändigt** (`persist.sh:4-5`): "SELinux blocks EXEC of cache_file, but
  read+interpret is allowed (sh lives on verity /system)". Dvs. triggern exekverar aldrig
  `cache_file` — den får `/system/bin/sh` (på verity-skyddad `/system`, alltså en betrodd
  tolk) att *läsa och tolka* skriptet. Detta är svaret på "hur överlever det verity":
  payloaden ligger på `/cache` (inte verity), tolken på `/system` (verity = orörd och trovärdig),
  och `/vendor`-patchen (3.4) ligger på `/vendor` som **inte** är dm-verity-skyddad — alla tre
  repon remountar `/vendor` rw fritt (`installer.py:702-773`, `provision.rs:31-40`, GogglesRoot-README:135).
- **Proof-logg** för bootverifiering: `persist.log` med `persist_ran_boot_<N>` /
  `rearmed_boot_<N>` + `persist_proof_ok` (`persist.sh:13-14`), som GUI:t läser för att
  bekräfta att triggern faktiskt körde efter reboot (`goggles_gui.py:558-577`).

SELinux-kontexter: `/cache/upgrade_test/*` → `cache_file:s0` (matchar våra fynd,
`n3-root-and-persistence.md:60-62`: `/cache` är `cache_file:s0`); skriptet flippar SELinux
permissive själv (§3.2) innan det gör något annat. Vilken domän som *kör* armade kommandot
dokumenterar inget av repon explicit — att pina den (init-spawnad tjänst via `upgrade_test.rc`)
är en öppen fråga, även på N3 (§5).

OTA/reboot-överlevnad: `/cache` överlever reboot men **wipas av OTA och factory reset**
(GogglesRoot-README:91). Konsekvens: triggern är per-firmware-generation och självstädande —
en OTA tar bort rotlagret men kan inte brickas av det.

### 3.4 Persistent root B — `gps.default.so`-carrier (OpenGoggles: DT_NEEDED, OpenG3: DT_INIT)

Carrier-vektorn matchar våra fynd exakt (`g3-root-and-comparison.md:53-61`): `dji_sys`
(`u:r:dji_services:s0`) öppnar GNSS-biblioteket en gång per boot ~15 s in
(via `libduml_hal.so` med fullständig sökväg + `dlopen`, "Opening GNSS lib ...").

- **OpenGoggles (DT_NEEDED-swap):** byte-exakt 18-byte-ersättning i `.dynstr`:
  `libandroid_net.so\0` → `/vendor/odji/b.so\0` (`installer.py:69-71`). Filer som skrivs:
  `/vendor/lib64/gps.default.so` (patchad i place), `/vendor/odji/*` (payload: `b.so`,
  `odji_boot.sh`, daemon, mods, teman). Kontext tvingas med
  `chcon -R u:object_r:vendor_file:s0 /vendor/odji` (`installer.py:1051`); filverifiering med
  MD5 efter skrivning; **live `dlopen()` + HMI-preflight innan någon fil rörs**
  (`installer.py:20-22`, `test_dlopen_gps`-payload). Skrivvägen är två-domän
  (`installer.py:746-773`): `su` äger remount rw, `dji_services` (via blackbox-RCE,
  `tools/root/vendor_push.py` — **vårt eget verktyg, vendorat i deras träd**) äger
  `vendor_file`-skrivningar; remount ro efteråt.
- **OpenG3 (DT_INIT-konstruktor):** patchar användarens *egen* kopia på PC:n
  ("extract → check → patch → push", `docs/PROVISIONING.md`), nekar allt utom den pinnade
  pristine-SHA:n eller deras egen patchade SHA (`install.rs:302-303, 363-368`), backar upp
  till `/data/openg3/gps.default.original` (mode 600, `install.rs:304, 413`), skriver med
  `cat > dest` som **bevarar inode och SELinux-etikett**, sha-verifierar på destinationen och
  återställer backupen automatiskt om verifieringen fallerar (`install.rs:392-408`).
  Konstruktorn (`goggles/gpshook/openg3_gps_ctor.S`) är freestanding aarch64 (raw syscalls,
  dubbel-fork, exec av `/vendor/openg3/openg3_boot.sh`, föräldern returnerar omedelbart).
- **Verity-frågan besvarad:** patchen överlever verity *eftersom* `/vendor` inte är
  verity-skyddad — bara `/system` är det (`restart_on_corruption`; OpenG3
  `provision.rs:26-28`: "one modified byte there and a reboot bricks the goggles with no known
  recovery"). Vad den **inte** överlever är en OTA (A/B updatern skriver om hela
  `vendor`-partitionen) eller factory reset — båda repon dokumenterar detta medvetet.

### 3.5 Unbrick/recovery vs vår `tools/safe-restore/safe_restore.py`

| Aspekt | OpenGoggles | OpenG3 | Vårt (`safe_restore.py` + `rescue-matrix.md`) |
|---|---|---|---|
| Nivå | fil (`gps.default.so`, `/vendor/odji`) | fil (`gps.default.so`, `/vendor/openg3`) | **partition** (alla 24 GPT + boot0/boot1, ej rpmb) |
| Backup | 4 nivåer: lokal `backups/<ts>/gps.default.so.stock` → på-enhet `/data/local/tmp/odji_backup/…`, `/vendor/odji/…`, `/data/local/tmp/odji_v71_bak/…` → "already stock" → **bit-exakt 18-byte-invers** ur live-filen (`installer.py:1170-1204`) | på-enhet `/data/openg3/gps.default.original` (600) + SHA-verifiering; NOBACKUP → hänvisar till DJI Assistant-reflash (`install.rs:453-466`) | manifest.json + sha256, re-read-bekräftad, `--complete`/`--live`-driftkontroll |
| Preflight före skriv | live `dlopen()` + HMI-check av kandidatfilen *innan* replace; MD5-readback efter; remount ro | patched-SHA måste matcha exakt, annars skrivs inget; auto-restore vid misslyckad verifiering | 9 gates (G1–G9: `--write`, sha, storlek, SKU, aktiv slot, `--allow-bootloader`, `--allow-env`, rpmb-block, rw-mount-check) + obligatorisk readback |
| Fastnad-USB-läge | `run_recover`: kill-switch `DISABLED`, stock-UI-återstart, försök `setprop sys.usb.config rndis,mass_storage,bulk,acm`, annars guidad fysiskt power-cycle (`installer.py:1320-1387`) | motsvaras av watchdog + kill-switch | rescue-matrix mode 3b (G3 `acm,adb` fastnat → power-cycle, live-verifierat 2026-12-11) |
| Boot-skydd över tid | UI-fallback efter 10 s + logg (`persist.sh:37-42`) | cross-boot fail-counter `MAXFAIL=5` + grace-ack 45 s + crash-supervisor 5/120 s + kill-switch (`openg3_boot.sh:44-58, 96-118`) | sys_perf permaroot med kill-switch `/data/dji/perma_off`; flock-crash-guard i vår mod-loader |

**Skillnad i filosofi:** deras recovery är *funktionsnivå* (återställ den fil du patchade, bevisa
med dlopen/MD5), vår är *platformnivå* (hel partitionsbackup före experiment, gated skrivning).
De utesluter inte varandra — deras filnivå-verifieringar är billiga och bör ligga *inuti* vår
`vendor`-patch-politik; vår partitionsbackup täcker det deras inte gör (boot0/boot1/env-brick).

### 3.6 Firmware-stöd (sammanfattning)

- OpenGoggles: G3 **1600** för analog-hooken (`analog_feature.py:33-35`, README Firmware-avsnitt); installerns inkremental-gate `{38460, 32055}` (`installer.py:52`); `enable_adb.py`-dokträngen nämner 1300 som den rekonstruerade referensen.
- OpenG3: G3 **1600** endast — nekar att röra enheten om `gps.default.so`-SHA:n avviker (`install.rs:364-368`).
- GogglesRoot-OpenDJI: G3 **1400** endast (vår hook-build); "the hooks are not interchangeable" (README:92).
- Vårt: G3 1400 live-verifierad (`g3-root-and-comparison.md`), N3-profiler i `n3-root-and-persistence.md`, G2-recon `zv900-goggles2-recon.md`.

---

## 4. Skillnader i säkerhet och reversibilitet

1. **Skrivyta och blast-radie.** OpenGoggles' rotlager (A) skriver **bara `/cache` + `/data/local/tmp`**
   — ingen stock-fil skrivs över, reversibilitet = ta bort filerna (GogglesRoot "Safety and brick-risk
   summary", README:126-136; "The goggles' AP bootloader partitions and `env` are never written").
   `gps.default.so`-lagret (B) och OpenG3 patchar en **stock-fil i `/vendor`** — reversibel endast
   via backup/invers/reflash. OpenG3 har den strängaste disciplinen (destinations-allowlist med
   exakt-en-path-undantag `provision.rs:31-40`, SHA-pinning av både före och efter).
2. **Fail-safe-täckning.** OpenG3 är ensamma om ett **cross-boot-värn**: räknare som stänger av
   persistensen efter 5 o-ackerade boots (`openg3_boot.sh:54-60`) — dvs. en trasig mod kan inte
   skapa en boot-loop över huvud taget. OpenGoggles har fallback inom booten (UI-fallback 10 s,
   watchdog "black-screen" i stacken) men **ingen self-disable över boots**; deras risk är att en
   dålig `persist.sh` kör varje boot för evigt (mänskligt avbrott krävs). Vår motsvarighet
   (flock-crash-guard, 5 orena starter/120 s → auto-disable) ligger inom-session, inte över boots.
3. **Verifikationsdjup.** OpenGoggles: dlopen-preflight + MD5 + chcon + två-domän-skrivning.
   OpenG3: SHA-pinning + verified-push (temp+mv+sha) + in-place-write med label-bevarande +
   auto-restore. Vårt: MD5 + remount-ro-policy (`SECURITY.md:5`), 9-gate-partitionsverktyg.
   Kombinationen OpenG3:s *push_verified* + OpenGoggles' *dlopen-preflight* är det bästa
   tillståndet och saknas delvis hos oss på filnivå.
4. **G3-restart-problemet.** Vår rescue-matrix fastslår att `reboot` är **nekat från adb-kontexten
   på G3** (LSM-vägg; fysisk power-cycle krävs, `rescue-matrix.md:75-77`). OpenG3 löser det:
   `runcon u:r:dji_services:s0 setprop sys.powerctl reboot` efter permissive-flip
   (`install.rs:483-492`). Det är en direkt förbättring av våra G3-procedurer.
5. **OTA-attityd.** Alla tre accepterar att root *inte* överlever OTA och använder det som en
   säkerhetsegenskap ("an OTA update cannot brick the install — it removes it"). Våra fynd
   (`lk-boot-and-slot-fallback.md:§3.3`, `update-engine-repair.md:§6`) ger den involuerbara
   motiveringen: OTA skriver hela `vendor`/`vendor_2`-partitioner och scrubbars sista 512 B av
   båda bootpartitionerna — en /vendor-patch **kan omöjligt** överleva OTA utan att OTA:s
   signaturkedja är bruten, så "self-removing on OTA" är rätt mål, inte en brist.
6. **Licens/politik.** OpenG3 (AGPL-3.0) shippar **inga DJI-blobbar** — extrahera-på-plats med
   SHA-pinning; OpenGoggles shippar öppna payloadbinärer men inga DJI-blobbar; GogglesRoot
   repackar våra MIT-artifacts. Om vi adopterar deras mönster måste vi hålla isär AGPL-kod
   (OpenG3) och MIT/originellt (OpenGoggles' persistens är enligt deras THIRD-PARTY.md:11-15
   "independent original work, developed before this project was aware of OpenDJI").

---

## 5. Portabilitet till N3 — fungerar deras G3-metod på N3:s firmware?

Per komponent (E3T-familjen `zv300`/`zv902` delar SoC, inte alla boot-egenskaper):

| Komponent | Portar till N3? | Motivering |
|---|---|---|
| Session root via DUML `07/64` | ❌ | N3 har ingen WMS-ADB-dörr i våra dumps; vår dörr är `19/31` (fw 0900) / `0x54/0x30` (1000+), `n3-root-and-persistence.md:1-2`, `rescue-matrix.md:51` |
| devmem-SELinux-flip | ⚠️ troligen, adres ej verifierad | Samma E3T-kernelfamilj, men `selinux_state`-adressen är kernel-build-specifik (OpenG3 behöver två adresser på G3 ensamt). Måste pinnas per N3-build innan användning |
| `upgrade_test` saved-command | ✅ **rimligen — huvudkandidat** | Vårt nyfunna `/system/etc/init/upgrade_test.rc` kör `upgrade_test $(cat /data/upgrade_test_param)` med saved-commands i `/cache/upgrade_test/` (N3, nytt fynd 2026-12). Samma primitiv som OpenGoggles' hela rotlager. Att verifiera på enhet: (1) att N3:s `upgrade_test`-binär tolkar samma tag-format (`upgrade_tag:client_saved_cmd_size` i `upgrade_info`), (2) vilken domän som kör det armade kommandot, (3) att den domänen får läsa `cache_file` + exekvera `/system/bin/sh` + skriva `persist.log`, (4) att `/dev/mem`-devmem-flip funkar från den domänen |
| `gps.default.so` DT_NEEDED/DT_INIT | ❌ **död på N3** | Verifierat: N3:s `gps.default.so` (130,936 B) laddas aldrig — ingen `gps.default`-literal i något laddande bibliotek, noll `dlopen` i `dji_sys`, GNSS går via `/dev/gps_dev`-duss_hal-noden; "orphaned vendor blob" (`n3-root-and-persistence.md:40-50`). Öppna framtida carrier-fönster noteras där: endast `libduml_util.so\0` (16 B) → `libodji_boot.so\0` (16 B) om en boot-laddad vendor-lib någonsin dyker upp |
| Boot-watchdog-mönstret (UI-swap, kill-switch, fail-counter) | ✅ | N3:s `dji_glasses` har 100 % sammanfallande key mappings/enheter med G3 (`g3-root-and-comparison.md:19`), och vår mod-loader är redan gemensam; dji_services kan mappa `vendor_file` men inte `/data` även på N3 (`selinux-and-injection.md`) — samma förutsättningar som OpenG3:s `/vendor/openg3`-placering bygger på |

**Svar på (b):** Deras G3-metod fungerar **inte rakt av** på N3 — men inte heller den behövs som helhet.
Session-root-dörren och `gps.default.so`-carriern saknar N3-ekvivalenter (förstnämnda löser vi redan
med `19/31`/`0x54/0x30`, senare är bevisat död). Det som **rimligen portar** — och som våra fynd nu
aktivt stöder — är `upgrade_test` saved-command-triggern som permaroot-ersättare/komplement till
`sys_perf`-filnamnshooks: den är oberoende av rotationsbeteendet, skriver inga stock-filer, och vi har
just hittat samma rc + saved-command-yta på N3. Portningen är ett avgränsat verifieringsarbete
(fyra punkter ovan), inte ett nytt RE-spår.

---

## 6. OpenDJI-artifact-ytan som GogglesRoot-OpenDJI bygger på (bryt inte)

GogglesRoot-OpenDJI konsumerar följande från vårt repo (`README:110-131`,
`app/analog_feature_odji.py:5-20`) — allt byggt 2026-12-10 ur `lap87/OpenDJI`:

- **Build-entréer:** `sdr/build.sh` (kräver `arm-none-eabi-gcc` + clang) och
  `mods/Makefile` med mål `CC=aarch64-linux-android28-clang all` (NDK r31-beta1 linux-arm64).
- **Artifact-filnamn (kontraktet):** `s2_ap_hook_g3.bin`, `s2_sdr_daemon`, `s2_usb3_ctl`,
  `die_probe`, `libodji_loader.so`, `mod_display_hook.so`, `mod_input_guard.so`,
  `mod_menu_inject.so`, `mod_analog_menu.so`, `mod_sdr_view.so`, `mod_sounds.so`,
  `mod_background.so` + `analog-menu/themes` (sex paletter).
- **On-device-layout-kontrakt:** `ODJI_MODS_DIR=/data/local/tmp/odji/mods` ("layout identical"),
  `analog.conf` (`mode=`), `analog-on`-markör, `sdr-canvas.bin`, `bringup_on.sh` med
  `HOOK=/data/local/tmp/s2_ap_hook_g3.bin` (retarget vs OpenGoggles' `s2_ap_hook.bin`),
  on-demand-utlösare: första `set-mode analog`-kommandot från menyn.
- **Våra tools de citerar/rekommenderar:** `tools/safe-restore/safe_restore.py backup`
  (rekommenderas före första install, README:113), `tools/root/vendor_push.py --probe`
  (`installer.py`-upströmen), `tools/root/adb_enable.py` ("DUML constants byte-identical",
  `installer.py:54`), `tools/keep_awake.sh`-mönstret.
- **De väntar på:** "Upstream OpenDJI has open PRs adding a native 1600 target" (README:92).

Konsekvens: byt inte namn på ovanstående artifacts eller flytta `ODJI_MODS_DIR` utan
deprecations-cykel; håll `sdr/build.sh` och `mods/Makefile`-mål stabil-API (namn + placering);
notera att OpenGoggles' vendorade träd (`analg3n-src/tools/`) innehåller en **gammal snapshot**
av vårt `tools/` (deras `safe_restore.py` skiljer från vår HEAD) — deras installer importerar
`tools/root/vendor_push.py` relativt den vendorade kopian, så förändringar i vår `rce_cmd`-signatur
påverkar dem först vid nästa omvendorisning.

---

## 7. Bör adoptera (prioriterat)

### 1. `upgrade_test` saved-command-trigger med delayed self-rearm — som N3-permaroot och G3-rotlager
**Vad:** `/cache/upgrade_test/`-triptyken (skript + `UP_INFO_BLK_UP_TEST_SAVED_CMD` +
`upgrade_info`-tagg), sh-prefix-mönstret (`/system/bin/sh` tolkar, exekverar aldrig `cache_file`),
den föräldralösa 8-s-re-armen (loader rm:ar blockfilen efter `system()`), och proof-loggen för
bootverifiering.
**Varför:** (i) Vi har just hittat samma mekanism på N3 (`upgrade_test.rc` + `/data/upgrade_test_param`
+ `/cache/upgrade_test/`) — dvs. en validerad permaroot-väg som inte bygger på `sys_perf`-rotationens
kvirker (4-katalogs-armering, rotations-clear) eller på `boot-adb.sh`-filens existens; (ii) på G3 ger
den oss en persistent-root-design utan att röra någon stock-fil — säkrare än gps-patchen som första
steg och kompatibel med vår rescue-matrix (mode 2 "Root lost after reboot" löses utan host);
(iii) trivial reversibilitet och OTA-säkerhet (self-removing). Källor: `persist.sh`,
`goggles_gui.py:493-503`, GogglesRoot-README:13.
**Förbehåll:** pina N3-domän + tag-format på enhet (§5) innan vi gör den till default; behåll
`perma_off`-kill-switch-konventionen.

### 2. OpenG3:s anti-brick-watchdog + patch-disciplin — in i vår mod-framework och framtida G3-vendorpatch
**Vad:** cross-boot fail-counter med self-disable (`MAXFAIL=5` o-ackerade boots) + grace-ack
(`GRACE=45` s frisk boot nollställer räknaren) + kill-switch (`/data/.openg3_disabled`) +
crash-supervisor (5/120 s → stock-UI); SHA-256-pinning av både pristine och patchad fil;
`push_verified` (temp-namn + `mv` + sha-check); destinations-allowlist med exakt-path-undantag.
**Varför:** vår skyddsmodell slutar i dag vid sessionens slut (flock-guard inom session,
`rescue-matrix.md` mode 4) — en persistens-utrullning utan cross-boot-värn kan skapa en boot-loop
som bara OTA/factory-reset bryter. OpenG3:s mönster är det mest genomarbetade vi sett, gratis att
återimplementera i vår loader (`mods/loader/`) utan licenskontaminering (AGPL = reimplementera,
kopiera inte kod). Deras `/vendor/openg3`-insikt (mods under `vendor_file` så `dji_services` kan
mappa dem *under enforcing*; `/data/local/tmp` går inte) bekräftar vår `selinux-and-injection.md`-modell
och bör styra var vi lägger permaroot-payload på G3.
Källor: `openg3_boot.sh:22-58, 96-118`, `provision.rs:31-66`, `install.rs:289-447`.

### 3. OpenGoggles' filnivå-återställningsdisciplin för `/vendor`-patchar — in i `tools/safe-restore/`
**Vad:** (a) live `dlopen()` + HMI-preflight av *kandidatfilen* innan den ersätter stock-filen,
(b) 4-nivåers backup-sökning som slutar i **bit-exakt 18-byte-invers rekonstruktion** ur den
patchade live-filen (sista utväg utan backups), (c) MD5-readback + `chcon u:object_r:vendor_file:s0`
+ remount-ro efter skrivning, (d) `run_recover`-mönstret för fastnad `acm,adb`-komposition
(kill-switch → stock-UI → guidad power-cycle).
**Varför:** när vi implementerar G3:s gps-patch (vår `g3-root-and-comparison.md:61` kräver
"backup-first + MD5-verify + revert") ger detta konkreta, fältprövade byggen för varje moment;
invers-rekonstruktionen är ett unikt sista skyddslager när backup saknas; `run_recover` matchar
vår rescue-matrix mode 3b men är automatiserad. `safe_restore.py` behåller sin partitionsroll —
detta är komplementet på filnivå.
Källor: `installer.py:876-953` (backup+patch), `:1165-1262` (4-nivåers restore), `:1320-1387` (recover).

### Bonus (nämnas, ej topp-3)
- **`runcon u:r:dji_services:s0 setprop sys.powerctl reboot`** (OpenG3 `install.rs:483-492`):
  mjuk-reboot på G3 trots LSM-väggen från `su:s0` — förenklar varenda G3-procedur i rescue-matrix
  som i dag slutar med fysisk power-cycle.
- **Andra `selinux_state`-adressen `0x017E6888` + struktursignatur-guard** (OpenG3
  `provision.rs:87-89`): gör vår devmem-flip säkrare mot kerneldrift.
- **On-demand modem-hook** (GogglesRoot v1.0.21): hooka Sparrow2 vid första ANALOG-val i stället
  för vid boot — sänker boot-risk och boot-tid; överväg som default i vår N3/G3-stack.
- **`persist.sh`-stalfrekvens-fårstack:** GogglesRoot-variantens per-boot-städning (radera
  `sdr-canvas.bin`, nollställ `mode=`) förhindrar frusna HUD-bildrader — detalj, men gratis.

---

## 8. Öppna frågor (att verifiera på enhet, i en separat session)

1. N3: pina `upgrade_test`-kedjan exakt — tjänstens användare/`seclabel` i `upgrade_test.rc`,
   tagg-tolkning (`client_saved_cmd_size`) i N3:s `upgrade_test`-binär, `cache_file`-åtkomst från
   den domänen, devmem-flip från densamma. (Uppdatera sedan `n3-root-and-persistence.md` §5 och
   `rescue-matrix.md` mode 2.)
2. G3: bekräfta att armade saved-commands kör med en domän som kan läsa `cache_file` + skriva
   `/cache/upgrade_test/persist.log` (OpenGoggles bevisar det indirekt via proof-loggen men
   namnger inte domänen).
3. G3 1600: vår `gps.default.so`-SHA för 1400 vs OpenG3:s pinnade 1600-SHA (`57a7043d…`) —
   lägg upp en firmwar matris om vi bygger en egen patch.
4. Kompatibilitet OpenGoggles-installer ↔ vår vendorade `vendor_push.py`-snapshot i deras träd
   (om vi ändrar `rce_cmd`-API:et, meddela upstream).

---

## 9. Källor (primära, alla under detta repo)

- `references/repos/morrob955/OpenGoggles/` — `README.md` (34-62, 148-160), `app/persist.sh`,
  `app/enable_adb.py`, `app/goggles_gui.py` (42-110, 417-577), `app/analog_feature.py`
  (143-152, 344-436), `analog_bundle/analg3n-src/installer/installer.py` (1-80, 337-384, 445-520,
  702-773, 842-953, 969-1163, 1165-1428), `THIRD-PARTY.md` (11-15).
- `references/repos/LeZed97/OpenG3/` — `README.md`, `docs/PROVISIONING.md`, `docs/SAFETY.md`,
  `desktop/openg3-core/src/provision.rs`, `desktop/openg3-core/src/duml.rs`, `desktop/openg3-core/src/gpshook.rs`,
  `desktop/openg3/src/install.rs`, `goggles/gpshook/openg3_gps_ctor.S`, `goggles/scripts/openg3_boot.sh`.
- `references/repos/instant-picture/GogglesRoot-OpenDJI/` — `README.md` (6-13, 26, 89-113, 115-131),
  `app/goggles_gui.py` (45-110, 548), `app/analog_feature_odji.py` (5-32, 178-185, 299-317, 411-417),
  `analog_bundle/bringup_on.sh`.
- Vårt: `findings/root-and-security/g3-root-and-comparison.md`, `n3-root-and-persistence.md`,
  `rescue-matrix.md`, `lk-boot-and-slot-fallback.md`, `selinux-and-injection.md`,
  `n3-permaroot-hunt.md`; `tools/root/adb_enable.py`, `tools/root/vendor_push.py`,
  `tools/safe-restore/safe_restore.py`; `SECURITY.md`.
