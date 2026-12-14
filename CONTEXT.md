# CONTEXT.md — État d'avancement du projet Volti (`A2DP-DSP`)

- **Dernière mise à jour** : `2026-12-14`
- **Branche** : `main`
- **Plateforme** : Firmware C++ natif **ESP-IDF v6.1.1** pour `ESP32` (`ESP32-WROVER-IE-N4R8`, carte custom `Volti_MB`), prêt pour migration `ESP32-S31` + WebApp PWA / APK Android Capacitor (`webapp/`).

## 0. Coordination multi-agents (`2026-12-10`)

| Domaine | Responsable |
| :-- | :-- |
| `webapp-v2/` (UI/UX, écrans, `ui/kit.tsx`, charte `webapp-v2/CG_Volti.md`, `SoonRow`, assistant 1ʳᵉ connexion, calibration micro côté téléphone) | Claude Code |
| `main/` (firmware, DSP, OTA, LED RMT, tests hôte, flash `/dev/ttyUSB0`) et `hardware/` (`.esch2`, netlist) | Antigravity |
| Protocole BLE (`CHAR_*`, nouvelles commandes) | Contrat écrit en §0.1, puis Antigravity implémente le firmware et Claude l'UI |

- **Un seul agent par dossier à la fois** ; commiter son lot avant de passer la main. `webapp/` (v1) est **gelée**.
- **`CONTEXT.md` est partagé** : relire le fichier juste avant de l'éditer, ne modifier que ses propres sections (Claude : WebApp v2 + lignes app de la TODO ; Antigravity : firmware, hardware, BLE, pièges firmware), éditions ciblées plutôt que réécriture.
- **APK v2** : Antigravity peut la recompiler (`npm run build && npx cap sync android && cd android && ./gradlew assembleDebug`) sans modifier `webapp-v2/src` ; toute modif d'UI passe par Claude.
- Si une commande BLE change, mettre à jour `webapp-v2/src/ble/voltiBle.ts` / `types/volti.ts` (Claude) et `FACTORY_PROFILES` ↔ `kPresets` ensemble (§5).

### 0.1 Contrats BLE à venir (syntaxe à figer ici avant implémentation)
- `prof` (profils stockés dans l'enceinte) : *à définir*.
- `led` (bandeau WS2812B, **implémenté firmware `2026-12-10`**) :
  - Caractéristique `CHAR_LED` `a2d00008-5a3c-4f2e-9b10-1234567890ab` (Read / Notify + CCCD) -> JSON `{"m":0..7,"br":0..100,"c":"#RRGGBB","spd":0..100,"sens":0..100,"n":1..120,"st":0|1,"max":120}`.
  - Modes `m` : `0=off`, `1=status`, `2=solid`, `3=breath`, `4=pulse`, `5=vu`, `6=spectrum`, `7=rainbow`.
  - Commandes `CHAR_CMD` / CLI : `led` (état), `led on|off|reset`, `led mode <nom|0..7>`, `led bri <0..100>`, `led color <#RRGGBB|r g b>`, `led speed <0..100>`, `led sens <0..100>`, `led count <1..120>`, `led status <0|1>`.
- `dmx` (DMX512-A maître, **implémenté firmware `2026-12-10`**) :
  - Caractéristique `CHAR_DMX` `a2d00009-5a3c-4f2e-9b10-1234567890ab` (Read / Notify + CCCD) -> JSON `{"en":0|1,"sy":0|1,"bo":0|1,"br":0..100,"stb":0..100,"ast":0|1,"fl":0|1,"mm":0..4,"ms":0..100,"mr":0..100,"mp":0..255,"mt":0..255,"c":"#RRGGBB","ch":0..512,"f":[[addr,prof,role,bri,en],...]}` (12 slots, ≤ 320 o).
  - Profils `prof` (`0..10`) : `0=dim`(1), `1=rgb`(3), `2=rgbw`(4), `3=rgbwa`(5), `4=drgb`(4), `5=drgbw`(5), `6=drgbwa`(6), `7=drgbws`(6), `8=drgbwas`(7), `9=mh9`(9: Pan,Tilt,Spd,Dim,Stb,RGBW), `10=mh11`(11: Pan16,Tilt16,Spd,Dim,Stb,RGBW).
  - Rôles `role` (`0..6`) : `0=all`, `1=bass`, `2=mid`, `3=high`, `4=left`, `5=right` (miroir Pan lyre), `6=segment`. Modes lyre `mm` (`0..4`) : `0=static`, `1=sweep`, `2=circle`, `3=fig8`, `4=beat`.
  - Commandes `CHAR_CMD` / CLI : `dmx [on|off|reset]`, `dmx sync <0|1>`, `dmx bo <0|1|toggle>`, `dmx bri <0..100>`, `dmx strobe <0..100>`, `dmx astrobe <0|1>`, `dmx flash [on|off|50..3000]`, `dmx color <#RRGGBB>`, `dmx mh <mode> [spd] [rng]`, `dmx pt <pan> <tilt>`, `dmx fix <1..12> <addr|off> <prof> [role] [bri] [0|1]`, `dmx ch <1..512> <0..255>|clear`.
- UI `webapp-v2` des contrats `led` et `dmx` : **branchée** (`2026-12-10`).
- `sound` (sons système, **implémenté firmware `2026-12-13`**, pas de caractéristique dédiée) : commandes `CHAR_CMD` / CLI `sound` (état `sound: ON vol=50%`), `sound on|off`, `sound vol <0..100>`, `sound boot|shutdown|connect|disconnect|pair` (joue le son). NVS `snd_v1`, `toJson()` inchangé. UI : à brancher (Claude, `SoonRow` « sons »).
- `ota` (mise à jour firmware BLE + APK, **contrat figé `2026-12-10`, détail complet `docs/OTA.md`**) : manifeste `manifest.json` dans la release GitHub *Latest* (dépôt public `julienchavas/Volti`, builds par clé `<chip>-r<hw>`, `minApp`/`minFw`, sha256) ; `CHAR_OTA` `a2d0000a-5a3c-4f2e-9b10-1234567890ab` (Read / Notify + CCCD / Write No Resp) -> JSON `{"fw","chip","hw","proto","idf","part","max","st":0..4,"off","sz","err":0..7}` ; commandes `ota`, `ota begin <taille> <sha256> [version]`, `ota end`, `ota abort` ; données = `uint32 LE offset` + ≤ 496 o, ack `off` tous les 4096 o, fenêtre app 8 Kio. Firmware à faire (Antigravity) : `PROJECT_VER`, table `ota_0/ota_1/otadata` (dernier flash USB), rollback. UI v2 : **branchée** (démo).

## 1. Architecture matérielle & logicielle en place

- **Audio & Codec (`Volti_MB`)** : `ES8388` en I2S full-duplex (`MCLK=0, BCK=5, WS=25, DOUT=26, DIN=35`, 44,1 kHz 16 bits stéréo) + I2C (`SDA=18, SCL=23`, auto-probe `0x10`/`0x11`).
- **Contrôles** :
  - 3 potentiomètres EQ physiques sur la carte proto actuelle (`BASS=IO13` ADC2, `MID=IO39` ADC1, `TREBLE=IO36` ADC1) avec *soft-takeover* actif par défaut (`A2DP_DSP_POTS_DEFAULT_ACTIVE=1`), volume analogique `RJ1` en sortie (`A2DP_DSP_ENABLE_MASTER_VOL_POT=0`), bouton source désactivé (`BOARD_SOURCE_BTN_GPIO=-1`).
  - Console série CLI (`115200 bauds`) + serveur BLE GATT (`tools/web_tuner.html`, MTU 517).
- **DSP Faust C++ (`main/dsp/dynamic_bass_dsp.h`)** : passe-haut subsonique, Dynamic Bass Boost (2f/3f + AGC), EQ 3 bandes, Confort 3500 Hz, volume maître perceptuel, limiteur stéréo + `softCeil`.

## 2. Ce qui est fait & vérifié

### Firmware & Audio
- **Adaptation `Volti_MB` + init ES8388 (`esp-adf`)** : `main/board_config.h`, `main/audio/es8388_driver.{h,cpp}`, `main/control/pot_controller.cpp` (Core 1), `main/control/ble_gatt.cpp`, `sdkconfig.defaults*`.
- **Commandes diagnostic & BT** : `btmode [dual|classic]`, `reboot`, `tone [freq] [ms]`, `regs`, `mix <bt> <aux>`, `echo <mix> [ms]`.
- **Validation oscilloscope (carte réelle)** : `tone 440 3000` (`-6 dBFS`) mesuré à **`1,3 Vpp`** (`codec_vol 91`, 0 dB) et **`2,2 Vpp`** (`codec_vol 100`, +4,5 dB) autour de `VMID = 1,5 V`.
- **Mode Mix / Karaoké (`source mix`)** :
  - `main/dsp/dynamic_bass_dsp.h` : 25 paramètres dont `bt_mix` (`0..100%`), `aux_mix` (`0..200%`), `mic_hpf` (passe-haut voix 100 Hz), `echo_mix` (`0..100%`), `echo_ms` (`60..250 ms`, buffer `12 Ko` SRAM). L'AUX contourne le Dynamic Bass Boost.
  - `main/audio/audio_pipeline.{h,cpp}` : `AuxMixRing` (~23 ms max), bascule continue sur `processMixAuxOnlyBlock()` quand l'A2DP est en pause, DMA I2S `6×256` et paquets A2DP `2048` octets.
  - `main/params/dsp_params.{h,cpp}` : NVS `state_v6`, preset `karaoke`, `source <auto|bt|aux|mix|next>`.
  - `main/control/ble_gatt.cpp` : `ESP_GATT_MAX_ATTR_LEN` + MTU `517` pour envoyer les 25 paramètres JSON en une notification (`<= 514` octets).
  - `tools/web_tuner.html` & `README.md` mis à jour.
- **Double PEQ 15 bandes (Calibration REW + EQ Utilisateur, `2026-12-09`)** :
  - `main/dsp/peq_types.h` & `main/dsp/dynamic_bass_dsp.h` : deux bancs stéréo 15 bandes (`fUserPeq`, `fCalPeq`, filtres `PK`/`LS`/`HS` calculés en `double`, bandes plates/coupées ignorées).
  - `main/params/dsp_params.{h,cpp}` & `main/audio/audio_pipeline.{h,cpp}` : NVS `peq_v1`, commandes `eqmode`, `cal`, `peq`, `peq_reset`, `peq_list`.
  - `main/control/ble_gatt.cpp` : caractéristiques dédiées `CHAR_CAL` (`a2d00004-...`) et `CHAR_PEQ` (`a2d00005-...`) sans toucher à `toJson()`.
- **Contrôle média AVRCP (`2026-12-09`, flashé & validé en série sur carte avec Galaxy S23 Ultra)** : métadonnées (titre/artiste/album/durée/position) reçues, `media toggle` pause/reprise OK ; tas libre après boot `37 672` o (min `29 748` o) à surveiller.
  - `main/audio/media_types.h` (`MediaCommand`, `MediaInfo` : titre 96 / artiste 64 / album 48 octets UTF-8 tronqués proprement) ; `audio_pipeline.{h,cpp}` : callbacks AVRC (connexion, métadonnées titre/artiste/album/durée, statut, position toutes les 5 s, changement de piste) + repli statut via état audio A2DP, `mediaCommand()` / `mediaInfo()`.
  - `dsp_params.{h,cpp}` : commande `media [play|pause|toggle|next|prev|stop]` (sans argument = infos piste) + `mediaToJson()` (pire cas 483 octets ≤ 509).
  - `ble_gatt.{h,cpp}` : caractéristique `CHAR_MEDIA` (`a2d00006-...`, Read/Notify + CCCD propre) ; `BleNotify` utilise des bits de notification (état / média), pile 4096.
  - `webapp/` : `MediaPlayer.tsx` dans la carte principale (titre, artiste, progression interpolée, ⏮ ⏯ ⏭, mode démo), `voltiBle.ts` abonnement MEDIA optionnel (compatible ancien firmware).
- **Ergonomie : réponses BLE, sauvegarde auto, volume AVRCP (`2026-12-09`, flashé ; série validée, BLE/app à tester)** :
  - `ble_gatt.cpp` : commandes BLE mises en file (`BleCmd`, cœur 0, pile 5120, file 8) → plus jamais exécutées dans la tâche Bluedroid. Nouvelle caractéristique `CHAR_REPLY` (`a2d00007-...`, Read/Notify) : préfixe optionnel `#<id> <cmd>`, réponse `"<ack>,<id>,<ok>,<part>,<count>\n<texte>"` découpée en morceaux UTF-8 (≤ 2048 o), erreurs prioritaires.
  - `dsp_params.cpp` : sauvegarde auto NVS `A2DP_DSP_AUTOSAVE_DELAY_MS=5000` (`board_config.h`) après tout changement (tâche `Autosave`, cœur 0) — validé : « Auto-saved » ~5 s après `set`. `reset` est donc persistant.
  - Volume utilisateur = volume AVRCP du téléphone : commande `avol [0..100]` (synchro téléphone validée), `"v"` ajouté au JSON MEDIA. `master_vol` (`vol`) = plafond DSP expert, `codec_vol` = plafond codec expert.
  - `webapp/` : pastille « ✓ Synchronisé / Envoi… / Non confirmé », messages d'erreur à l'écran, console affichant les réponses, bouton « Sauver NVS » supprimé, curseur principal = `avol`, carte expert « Limites de niveau » (Labo DSP). APK debug reconstruite (`4,6 Mo`).
  - Tas libre après boot : `35 600` o (min `27 500` o).
- **Hygiène dépôt (`2026-12-09`)** : `dsp/compile_faust.sh` ne peut plus écraser `main/dsp/dynamic_bass_dsp.h` (écrit à la main) → sortie `dsp/generated/` ; en-tête « référence uniquement » dans `dsp/dynamic_bass.dsp`. `webapp/node_modules/` et `webapp/dist/` retirés de l'index Git (`git rm --cached`, indexé non commité) + `.gitignore` racine complété.
- **Vérifications récentes (`2026-12-09`)** :
  - Tests unitaires DSP hôte (`g++ -std=c++17 -O2 -Wall -Wextra -Werror`) : **PASS** (`calPk=-6.00 dB`, `calLs=+5.89 dB`, `peq15Diff=-12.00 dB`).
  - Build ESP-IDF v6.1.1 (`idf.py build && idf.py size`) avec AVRCP : **OK** (`a2dp_dsp.bin` = `0x11ae30` octets, 56 % libre en partition app ; DRAM statique = `69 791 / 124 580` octets, 56,02 %).
  - WebApp `tsc --noEmit` + `npm run build` : **OK**.
- **Contrôle LED WS2812B (`2026-12-10`, compilé & testé sur hôte ; à flasher sur carte)** :
  - `main/led/led_types.h`, `main/led/led_effects.h`, `main/led/led_controller.{h,cpp}` : pilote RMT TX natif ESP-IDF (`esp_driver_rmt`, 10 MHz, GRB, gamma 2.2, `GPIO 27` sur ESP32 / `GPIO 13` ESP32-S31, `LedCtrl` cœur 0 pile `2560` o, max `120` LED, défaut `24` LED à `30%`).
  - `main/dsp/dynamic_bass_dsp.h` & `main/audio/audio_pipeline.{h,cpp}` : métriques audio lock-free (`bass`, `mid`, `high`, `peak_l/r`, `limiting`) publiées en atomiques.
  - `main/params/dsp_params.{h,cpp}`, `main/control/ble_gatt.{h,cpp}`, `main/main.cpp` : NVS `led_v1`, CLI/BLE `led ...`, caractéristique `CHAR_LED` (`a2d00008-...`), feedback visuel changement de source/mute.
  - Tests hôte (`ledBass=113`, `ledQuiet=0`, modes/gamma/GRB) : **PASS** ; Build ESP-IDF (`idf.py build && idf.py size`) : **OK** (`a2dp_dsp.bin` = `0x123300` o, 55 % libre ; DRAM statique = `70 507 / 124 580` o, 56,60 %, `+716` o).
- **Contrôle DMX512-A (`2026-12-10`, compilé & testé sur hôte ; à flasher sur carte)** :
  - `main/led/dmx_types.h`, `main/led/dmx_engine.h`, `main/led/dmx_controller.{h,cpp}` : UART2 natif 250 kbps 8N2 (`GPIO 32` sur ESP32 / UART1 `GPIO 14` ESP32-S31), partagé dans `LedCtrl` (cœur 0, pile `3072` o, init paresseuse si `en=1`), 12 projecteurs (RGBWA ambre, lyres 9/11 ch avec miroir Pan `left/right`), synchro LED/segments, strobe audio sur kick, flash/blinder, blackout, overrides canaux bruts.
  - `main/params/dsp_params.{h,cpp}`, `main/control/ble_gatt.{h,cpp}`, `main/main.cpp` : NVS `dmx_v1`, CLI/BLE `dmx ...`, caractéristique `CHAR_DMX` (`a2d00009-...`).
  - Tests hôte (`dmxSlots=100`, `panSum=65535`, RGBWA/strobe/flash/blackout) : **PASS** ; Build ESP-IDF (`idf.py build && idf.py size`) : **OK** (`a2dp_dsp.bin` = `0x12b2a0` o, 53 % libre ; DRAM statique = `71 427 / 124 580` o, 57,33 %, `+920` o).
- **Sons système (`2026-12-13`, compilé V1 & V2, non flashé/écouté)** : `main/audio/system_sounds.h` (synthèse 5 carillons : démarrage, extinction, connexion, déconnexion, appairage ; enveloppes sans clic), `audio_pipeline.{h,cpp}` (tâche `SysSound` cœur 0 + file, `playSystemSound`, hooks A2DP connect/disconnect et GAP pairing via `VoltiA2dpSink`), `power_controller.cpp` (son d'extinction joué AVANT coupure ampli ; V1 : `poweroff` exécute aussi le callback), `main.cpp` (son de démarrage après `PowerController::begin`), `dsp_params.{h,cpp}` (cmd `sound`, NVS `snd_v1`). Défaut ON, volume 50 %. Builds `REV=2` `0x12e330` o, `REV=1` `0x12d440` o (53 % libre), DRAM `72 019 / 124 580` o (57,81 %, +568 o). Piège : `idf.py -D CMAKE_CXX_FLAGS=` vide ne retire pas `-DBOARD_VOLTI_REV=2` → `idf.py fullclean` avant de revenir en V1.
- **Support `BOARD_VOLTI_REV 2` & `PowerController` (`2026-12-10`, compilé V1 & V2)** :
  - `main/board_config.h` : `BOARD_VOLTI_REV` (`1` = `Volti_Proto` par défaut, `2` = `Volti_Core` V2 avec `BASS=IO34` ADC1, `BTN_SRC=IO13`, `PWR_HOLD=IO4`, `PWR_BTN_SENSE=IO21`, `AMP_EN=IO19`). Compatibilité `ESP32-S31` préservée.
  - `main/control/power_controller.{h,cpp}` + `main/main.cpp` + `main/params/dsp_params.{h,cpp}` : maintien `PWR_HOLD` dès `app_main()`, démuting ampli `AMP_EN` après 300 ms, extinction par appui long 2 s (overlay rouge + mute + sauvegarde NVS + coupure `AMP_EN` puis `PWR_HOLD`), commandes CLI `power`, `amp [0|1]`, `poweroff`.
  - Builds ESP-IDF `BOARD_VOLTI_REV=1` et `BOARD_VOLTI_REV=2` : **OK** (`0x12bbe0` o, 53 % libre ; DRAM `71 451 / 124 580` o, 57,35 %). Tests hôte : **PASS**.

### WebApp PWA & Android APK (`webapp/`, Preact + Vite + Capacitor v7) — **gelée** (`2026-12-10`) : plus d'évolution, tout se fait dans `webapp-v2/`
- **Page de connexion animée & auto-connexion annulable (`2026-12-09`)** : `ConnectScreen.tsx` + `voltiBle.ts` (radar animé, barres RSSI, badge *Appairé audio* via `getBondedDeviceNames()`, auto-connexion 2,2 s annulable, transition animée vers `Son & EQ`).
- **Calibration REW + EQ 15 bandes synchronisés (`2026-12-09`)** :
  - `Son & EQ` : `3 bandes` / `15 bandes` (`ParametricEq15.tsx`, `PK/LS/HS`, gain dB, freq log, Q, poignées `FreqChart.tsx`) synchronisé en direct avec `CHAR_PEQ` / `peq eq`.
  - `Labo DSP` : carte **Calibration Acoustique (REW)** avec import direct `.txt` (`rewParser.ts`), courbe dédiée `FreqChart`, 15 bandes `PK/LS/HS` synchronisées (`CHAR_CAL` / `peq cal`) et **explications en 1 ligne** sur tous les réglages.
- **Logo Volti intégré** : PNG extraits de `volti_logo.svg` (`public/logo.png`, `icon-192.png`, `icon-512.png`, mipmaps Android).
- **Android Studio, SDK 35, JDK 21 & APK vérifié (`2026-12-09`)** : `Android Studio` (`2026.2.3.6` dans `/home/jch/android-studio`), `SDK 35` (`/home/jch/Android/Sdk`), `OpenJDK 21` (`/home/jch/.local/jdk-21`). Build `npm run build`, `npx cap sync android` et `./gradlew assembleDebug` **OK** -> `webapp/android/app/build/outputs/apk/debug/app-debug.apk` (**4,4 Mo**).

### WebApp v2 (`webapp-v2/`, refonte, `2026-12-10`) — seule app maintenue
- **Projet séparé** (Preact + Vite + Capacitor 7, `appId com.volti.app` ≠ v1 → les 2 APK cohabitent). Logique copiée de la v1 : `ble/voltiBle.ts`, `types/volti.ts`, `dsp/*` (à garder synchronisés si le protocole BLE change).
- **Identité** (charte **`webapp-v2/CG_Volti.md`** ; `webapp/CG_Volti.md` = archive v1, inspiration Bose/Sony/Deezer) : surfaces mates sans halo ni contour, arrondis réduits (`--r-lg 9 / --r-md 6 / --r-sm 4 px`) (bulles détachées par la teinte, sélection = aplat teinté), or réservé à l'actif, gros titres, pièce signature = molette de volume circulaire (`VolumeDial`), pochette neutre (initiale), faders verticaux EQ, icônes maison (`ui/icons.tsx`).
- **Passe design « unslop » (`2026-12-14`)** : Inter embarquée (`src/fonts/InterVariable-latin.woff2`, 100 Ko, OFL ; Android affichait Roboto) + précache PWA `woff2` ; typo 11/12/13/15/17/22/28/72 px, graisses 300–600, plus de capitales espacées ; espacements sur grille 4 px ; nombres FR (`fmt` de `kit.tsx` : virgule, signe −) ; onglets en `--muted` (contraste 2,9 → 6:1), plus de texte en `--faint` ; pochette fixe sans barres animées ; logo V simplifié (icône `logo`) dans l'app bar et l'écran de connexion, `public/icon.svg` (haut-parleur inutilisé) supprimé ; écran de connexion : graduations de la molette (`DialScale`) avec vague dorée pendant la recherche ; Lyres en `Picker` ; textes Expert en français ; une icône par fonction ; blocs CSS de surcharge fusionnés dans les règles de base (rendu vérifié identique au pixel près) ; une seule courbe `--ease`. Couleurs par fonctionnalité (or/émeraude/glacier) conservées à la demande de l'utilisateur. Charte `CG_Volti.md` à jour. Build OK, captures `?demo` vérifiées ; non testé sur téléphone.
- **Architecture** : `state/useVolti.ts` (tout l'état + actions), `ui/kit.tsx` (Row, ToggleRow, Segmented, Slider avec reset visible + vibration à 0 dB, Fader, SoonRow), `sound/catalog.ts` (libellés FR, `BASS_MODES` = 6 presets Dynamic Bass Off/Naturel/Punch/Petit HP/Profond/Nuit avec explication courte (simple) et complète (Expert), profils usine, registre `FUTURE`). `components/BassSelector.tsx` (Écoute + Son) : grille 6 modes + « Personnalisé » (→ page Moteur, retour à l'onglet d'origine), mention bleue « Psycho-acoustique · AGC », valeurs chiffrées en Expert ; courbe pointillée bleue du moteur visible aussi en mode simple.
- **Onglets** : Écoute épurée (molette AVRCP, lecteur, source, Profil et Graves en `Picker` = choix courant seul + feuille montante `Sheet` ; couleur uniquement sur le petit texte à droite des titres ; « Personnalisé » des graves seulement en Expert), Confort, « Maintenir pour comparer » = bypass momentané) / Son (courbe, EQ 3 faders ou 15 bandes en Expert, Graves, Confort, profils perso) / Karaoké (mix, écho, anti-souffle, entrée codec en Expert) / Réglages (nom, potards, Lumières, Mise à jour, mode Expert → Limites, Calibration REW, Moteur de graves, Codec, Console).
- **Lumières LED + DMX branchées (`2026-12-10`)** : `src/lights/lights.ts` (UUID `CHAR_LED`/`CHAR_DMX`, catalogues modes/profils/rôles, décodage JSON, `formatFixCmd`), `voltiBle.ts` (`setLightListener`, `refreshLights`, abonnements optionnels → `null` si firmware sans éclairage), `useVolti` (`led`, `dmx`, `setLed`, `setLedOn`, `setDmx`, `setFixture`, `dmxFlash`, `dmxChannel`, `resetLights`). Réglages → **Lumières** (`screens/LightsPage.tsx`) : aperçu animé du bandeau, interrupteur + `Picker` animation, luminosité, nuancier (+ couleur libre), vitesse/sensibilité selon le mode, signalement ; DMX : sortie, Flash (maintenir), Blackout, suivre le bandeau, strobe audio/manuel, lyres (mouvement, vitesse/amplitude ou pan/tilt) ; **Mes projecteurs** : plan d'adressage, détection de chevauchements, feuille d'édition (adresse, type, rôle, intensité max, actif) ; Expert : nombre de LED, test de canal `dmx ch`, réinitialisations. Démo : 3 projecteurs fictifs. URL dev `&page=lights|fixtures`. Non testé sur carte.
- **Fonctions futures** : regroupées dans Réglages › **Fonctions à venir** (liste `SOON` de `screens/SettingsScreen.tsx`, `SoonRow` grisée sans étiquette) au lieu d'être dispersées dans les écrans : assistant, calibration micro, loudness, profil par source, indicateurs, partage QR, profils dans l'enceinte, suppression voix, ducking, anti-larsen, veille, sons, multi-Volti, code d'accès.
- **Dev** : `npm run dev` (port 5174), `?demo` et `?tab=sound|karaoke|settings` dans l'URL. Build `tsc` + `vite build` **OK** ; APK `webapp-v2/android/app/build/outputs/apk/debug/app-debug.apk` (**4,5 Mo**, permissions BLE + `VIBRATE`) — non testée sur téléphone.
- **Mise à jour OTA + APK (`2026-12-10`, contrat `docs/OTA.md`)** : `src/update/updates.ts` (manifeste GitHub via `CapacitorHttp` dans l'APK = sans CORS, cache 12 h, comparaison SemVer, téléchargement + vérif taille/sha256), `otaTransfer.ts` (`OtaSession` : begin → paquets offset LE avec fenêtre 8 Kio et reprise sur `off` → end), `useUpdates.ts` (identité `CHAR_OTA`, `null` = firmware trop ancien → « mise à jour par câble », confirmation/rollback détecté à la reconnexion). Réglages → **Mise à jour** (`screens/UpdatePage.tsx`) : version dispo + notes, progression %/temps restant, annuler/réessayer, ligne APK → page Release dans le navigateur, pastille or sur l'onglet Réglages ; Expert : puce/partition/protocole + installer un `.bin` local. Version app unique = `package.json` (`__APP_VERSION__` Vite, `versionName`/`versionCode = M*10000+m*100+p` lus par `build.gradle`). `tools/make_release_manifest.py` génère le manifeste. Démo simulée ; non testé sur carte (firmware OTA absent). APK release signée (keystore fixe) encore à mettre en place.
- **`README.md` (`2026-12-10`)** : version courte et simple (fonctions, dépôts/bibliothèques utilisés avec liens, build firmware/app, brochage, BLE, état) + captures v2 dans `docs/screens/` (régénérables via `?demo&tab=…`).

### Hardware EasyEDA Pro V3 (`hardware/Volti/sch/Schematic1/`)
- **Corrections appliquées (hors `Alimentation.esch2`)** :
  - `ESP32.esch2` : `BASS` déplacé de `IO13` → `IO34`, `Q5` (C→`EN`, E→`RTS`), ajout `C283`/`C284` (`100 nF`).
  - `Codec es8388.esch2` : `DGND` relié à `GND`, suppression `R733`, `R706`/`R711`/`R707`/`R708` → `0 Ω`, `R729`/`R730` → `10 kΩ`, ajout liaison AC `C285`–`C290` (`10 µF`) séparant `LIN1/RIN1` (Jack/RCA) et `LIN2/RIN2` (XLR) + découplage `LOUT1/ROUT1`.
  - `xlrrcajack.esch2` : `U41.2` séparé sur `IN_XLR_L`/`IN_XLR_R`, `U42` routé après `RJ1` + `R738` (`100 kΩ`).
  - `P8.esch2` : brochage TRS `PS1` corrigé (`S=AGND`, `R=IN_R_2`, `T=IN_L_2`).
- **Diagnostic alimentation proto actuel** : brownouts au boot causés par le montage d'un **`TPSM365R3` (300 mA)** au lieu du **`TPSM365R6` (600 mA)** pin-à-pin compatible (avec le module ±15 V `A0315S-2WR3`).
- **Architecture V2 modulaire & BOM (`hardware/Volti/V2_BOM_SPEC.md`, `2026-12-10`, schémas câblés & validés)** :
  - `Schematic_Volti_Core` (`ESP32.esch2`, `Alimentation.esch2`, `Codec es8388.esch2` ; feuilles obsolètes supprimées) : `ESP32-WROOM-32UE-N8` (`C701345`), alim 2 étages `6–48 V` (entrée V2.1 : `F1` 7 A + P-MOS idéal `Q_RP` `CJU30P10A` + TVS `SMBJ51A` + `C_BULK` 22 µF/63 V) + USB-C 5 V (`5,1 kΩ` CC1/CC2 + `B5819W`, ESD `USBLC6`) → Buck `LMR36520FADDAR` (`C1858395`, `5,31 V` → `5,0 V` FPWM 400 kHz) → `AP2114H-3.3` (`D3V3`, U5) + `TPS7A2033PDBVR` (`A3V3`), `SN74AHCT1G125DBVR` (`J_LED`), `100 Ω` sur `IO0`, `J_DMX` 4P, `J_CTRL` 6P, `J_AUDIO_IN` 6P, `J_AUDIO_OUT` 3P.
  - **Soft-Latch Power & Coupure Ampli (`6–48 V`)** : `J_PWR_BTN` 2P (`IO21` sense + `IO4` hold, `MMBT5401`/`MMBT5551`/`BAV70` + `BZT52C5V1`) + coupure high-side ampli (`IO19` → `CJU30P10A` + `BZT52C12` + `100 nF` soft-start, `KF301-5.0-2P`) ; corrigé V2.1 : pull-downs sur bases `Q_LAT`/`Q_DRV`.
  - 3 cartes d'extension câblées (`P1.esch2`) : `Volti_Ext_Audio` (`2× TLV9062IDR` sur `A3V3`, XLR/RCA/Jack, suppression `A0315S-2WR3`), `Volti_Ext_Pots` (`BASS=IO34` + `IO39/36` + bouton `IO13`), `Volti_Ext_DMX` (`CA-IS3098VW` + `SM712` + `120 Ω` + XLR `NC3FAH1`, `SEL`→`VISO` 5 V iso). `Volti_Proto` (`Schematic1/`) intact.
  - **`PCB_Volti_Core.epcb2` refait (Claude, `2026-12-11`, terminé)** : **90 × 45 mm**, 2 couches, composants face Top, 4× M3, zones Puissance (ouest) / Numérique / Analogique (est), connecteurs en bord. Cuivre analogique et puissance posés à la main ; `I2S_DIN` et `5V_SYS`→`U6` routés au routeur maison `hardware/pcb_rework/tools/mroute.py`. Plans GND (2 couches) + îlot AGND (polygone dans `NOTES_REPRISE.md` §7), seule liaison `R_GND_TIE`, 115 vias de couture, titres de blocs en sérigraphie. **DRC 0** (`includeGroups:true`), `format validate` = seulement les 13 `snapXSize` déjà présents. Rendus : `hardware/pcb_rework/renders/final_*.png`. Non vérifié physiquement.
    - **`2026-12-13` : routage auto rejeté par l'utilisateur.** Tout le cuivre non verrouillé (autorouteur EasyEDA ULTRA_FAST : numérique, D3V3, USB, une partie du 5V) et `I2S_DIN` (`mroute`) sont **supprimés** ; il reste 142 pistes verrouillées posées à la main (analogique + puissance), 155 vias verrouillés et les pours. Prochaines étapes : l'utilisateur replace des composants (vide côté droit), puis on définit les priorités signaux/alimentation, on chiffre 2 vs 4 couches, et Claude route à la main selon ces règles (autorouteur externe à évaluer). Le DRC n'est donc plus à 0 (connexions non routées).
    - **`2026-12-13` (suite)** : l'utilisateur a replacé la puissance, l'analogique (+≈5 mm vers l'est), l'USB/CP2102 et `J_LED` (bord nord, x≈64), et commencé à router à la main (USB, analogique). Claude a décalé `U1` de +5 mm (x 51), placé reset/boot (`Q_RST`/`Q_BOOT`/`R_DTR`/`R_RTS`/`SW_RST`/`SW_BOOT`) à l'ouest de l'ESP, `C_ESP1/2` près de la broche 3V3, le groupe LED (`U7`/`R_LED`/`C_LED_LS`) sous `J_LED` et les pull-ups I²C près de `FB_D3V3`. Il a aussi redessiné l'UART. DRC : plus que des « No Connection ». **À refaire au routage** : le polygone AGND (cluster déplacé) et les vias de couture.
    - **`2026-12-13` : routage terminé par Claude** (routeur octilinéaire maison, sans autorouteur EasyEDA, scripts restés dans le scratchpad hors dépôt). Règle de l'utilisateur : segments à 0/45/90° seulement, chaque coude chanfreiné à 45°, aucun angle droit. Elle est respectée sur tout le cuivre posé par Claude ; restent 14 segments hors 45° et 6 coudes à 90° sur des pistes verrouillées dessinées à la main (`5V_SYS`, `A3V3`, `VIN_PROT`, `BUCK_*`, `AMP_VOUT`, `CODEC_DVDD/VMID`, `RP_GATE`). AGND = rectangle de l'utilisateur x ≥ 71 mm ; le numérique n'y entre que dans la fenêtre du codec. Masse : 6 vias thermiques dans l'EP de `U8`, une via GND près de `C_CP3.2`, au centre de `U_ESD` et à côté de `U1.38`, couture à pas 2,5 mm hors ESP. `5V_USB` en 0,4 mm. **DRC 0, 0 ratline** (`includeGroups:true`) ; 463 pistes, 253 vias, ≈ 745 mm top / 339 mm bottom. Non commité.
  - **PCB `Ext_*` (`2026-12-11`, routés, DRC 0, 2 couches, connecteurs face avant côté bas)** : `Audio` `100,6 × 50,8 mm` (4 embases en façade + 2× M3, plan `AGND`), `DMX` `44,5 × 34,3 mm` (2× M3, plans `GND`/`GND_ISO` séparés ≥ 3,8 mm, zone interdite sous `U1`), `Pots` `48,3 × 22,9 mm` (axes `RK09` dépassent de 14 mm, plan `GND`). À vérifier : alignement façade des embases (plans mécaniques).
  - **Révision V2.1 (`2026-12-11`, détail `hardware/Volti/V2_BOM_SPEC.md` §6)** : nouvelle page `Protection_V2_1` ; D1 SS510 supprimée (entrée ci-dessus) ; soft-latch corrigé ; `CP_VDD` séparé ; `U5` → `AP2114H-3.3` ; ESD USB `USBLC6` ; DMX `SEL`→`VISO` ; carte Audio refaite : récepteurs différentiels `TLV9062` en 3V3, entrées atténuées (XLR ×0,21, RCA/Jack ×0,47) ; LED : 5 V sur `J_LED` conservé, pas de limite logicielle, bandeau long = alim externe.
  - **Lisibilité (Claude, `2026-12-11`, netlists vérifiées identiques)** : toutes les pages V2 en blocs fonctionnels titrés et encadrés, désignateurs/valeurs repositionnés hors des fils, noms GND en double masqués. `Protection_V2_1` (4 blocs, cadre A4 ajouté) ; `Alimentation` (**A3**, 6 blocs + notes d'arbre d'alim ; seul le nom auto du net `R_G`/`Q_DRV` change) ; carte `Audio` (**A3**, flux entrées → récepteurs `U1A/U1B` → buffers `U2A/U2B` → connecteurs) ; `DMX` (côtés logique / isolé, masses `GND_ISO` dédiées) ; `Pots` (pistes doubles en parallèle). Cartouches personnalisés sur les 7 pages (Volti, V2.1, dessinateur, société, description). Ports → étiquettes en bout de fil ; désignateurs des 4 PCB replacés (32 mil). Reste : contrôle visuel sérigraphie PCB dans EasyEDA ; logo EasyEDA du cartouche non remplacé.

## 3. TODO prioritaire

- [ ] **Stabiliser l'alim du proto actuel** : ajouter un condensateur `220–470 µF` faible ESR sur `3V3` et/ou remplacer `TPSM365R3` par `TPSM365R6`.
- [x] **Refonte schéma V2 modulaire & firmware `BOARD_VOLTI_REV 2`** (`2026-12-10`) : schémas EasyEDA Pro des 4 cartes générés/validés + `PowerController` (`IO4/19/21/34/13`) compilé en V1 et V2. Reste : relecture visuelle EasyEDA des 4 PCB (alignement façade), test sur carte V2. Recommandations PCB Core : boucle de masse ampli (`J_AUDIO_OUT.AGND` + `J_AMP_OUT.GND`) → `R_GND_TIE` ≈ 10 Ω si bourdonnement (modif schéma à valider) ; `J_DMX` près de l'audio au bord sud (GND côté numérique).
- [ ] **Firmware audio (V2.1)** : augmenter le gain PGA d'entrée ES8388 (entrées atténuées XLR ×0,21, RCA/Jack ×0,47).
- [ ] **Finir validation proto** : tester les 3 potentiomètres EQ physiques et ajuster si besoin `BOARD_ES8388_DEFAULT_VOL` (actuellement `85 %` vs `91 %` pour `0 dB`).
- [ ] **Redéployer `webapp/dist/` (v1 gelée) sur le NAS (`192.168.1.62`)** — ou y déployer la v2 à la place.
- [ ] **Tester sur téléphone l'APK** `webapp/android/app/build/outputs/apk/debug/app-debug.apk` : lecteur AVRCP, `media next|prev`, curseur volume (synchro avec le téléphone), pastille Synchronisé, erreurs à l'écran, réponses console (`help` multi-morceaux).
- [ ] **App v2 `webapp-v2/`** (base faite le `2026-12-10`) : tester l'APK sur téléphone (dont Lumières LED/DMX avec le nouveau firmware) ; restent à faire : profils stockés dans l'enceinte (firmware), assistant de 1ʳᵉ connexion, puis brancher chaque fonction de Réglages › Fonctions à venir (`SOON`) au fur et à mesure des fonctions firmware ; régénérer les captures `docs/screens/` du README (design changé le `2026-12-14`).
- [ ] **Volume analogique `RJ1`** : option d'assemblage (monté / non monté) à prévoir au schéma.
- [ ] **Fonctions futures** :
  - Calibration auto de la pièce au micro du téléphone (balayage → banque `cal` 15 bandes, surtout atténuations 60 Hz–1 kHz).
  - OTA firmware (Antigravity) : implémenter `CHAR_OTA` + `ota begin|end|abort` selon `docs/OTA.md` (partitions `ota_0/ota_1`, rollback, `PROJECT_VER`) ; puis 1ʳᵉ release GitHub avec `manifest.json` et une APK release signée (keystore à créer, hors dépôt).
  - Karaoké : suppression de voix (L−R, graves en mono), ducking musique quand voix détectée, anti-larsen.
  - Profil automatique par source / téléphone (nom distant BT, AUX).
  - Loudness auto selon le volume ; indicateurs temps réel (crête, limiteur, AGC, spectre) ; partage de profil QR/lien ; veille auto + sons système ; commande groupée multi-Volti.
- [ ] **LED & DMX512** :
  - Firmware WS2812B (`CHAR_LED` `a2d00008-...`, `GPIO 27`) + DMX512-A (`CHAR_DMX` `a2d00009-...`, `UART2` `GPIO 32`) implémentés.
  - Matériel : `74AHCT1G125` (`GPIO 27`) et DMX isolé `CA-IS3098VW` (`GPIO 32`) déjà au schéma V2 ; bandeau long = alim externe (isolation galvanique critique pour éviter les boucles de masse audio).
  - UI `webapp-v2/` (Claude) : brancher page `Lumières` + ajouter page dédiée **DMX512** (Blackout, Flash blinder, Synchro LED, Strobe audio, Master dimmer, patch 12 projecteurs dont RGBWA & lyres 9/11 ch, mouvement Pan/Tilt, canaux bruts).
- [ ] **Sécurité BLE (plus tard)** : aucun appairage aujourd'hui, n'importe qui à portée peut renommer / redémarrer / `btmode classic`. Prévoir bonding LE Secure Connections ou code PIN applicatif avant diffusion.

## 4. Commandes rapides

```bash
# Build & taille (ESP-IDF v6.1.1 Linux)
source /home/jch/esp/esp-idf/export.sh
idf.py build && idf.py size

# Windows (2026-12-10, build OK 0x12bbe0 o) : bash scripts/fetch_components.sh
# puis . C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1 ; idf.py set-target esp32 ; idf.py build
# APK sous Windows : SDK Android absent (installer Android Studio + ANDROID_HOME)

# Flash & console (libérer d'abord le port avec Ctrl+] si monitor actif)
idf.py -p /dev/ttyUSB0 -b 460800 flash monitor

# WebApp PWA & synchro Android
cd webapp && npm run build && npx cap sync android
```

## 5. Pièges & invariants à respecter

- **BLE JSON** : la charge utile `toJson()` (25 paramètres) doit rester **`<= 514` octets** (MTU `517 - 3`).
- **Schéma `.esch2` EasyEDA Pro V3** : chaque ligne finit par `|` **sauf la dernière ligne** (aucun `|` ni `\n` final).
- **Ne pas modifier** `hardware/Volti/sch/Schematic1/Alimentation.esch2` sans demande explicite de l'utilisateur.
- **Compatibilité multi-cible** : préserver `CONFIG_IDF_TARGET_ESP32` et `CONFIG_IDF_TARGET_ESP32S31`.
- **`dsp/dynamic_bass.dsp` est une référence obsolète** : le DSP réel est `main/dsp/dynamic_bass_dsp.h` (écrit à la main). Ne jamais régénérer cet en-tête depuis Faust.
- **PSRAM** : la WROVER a 8 Mo de PSRAM mais l'`ESP32-S31` visé est en WROOM (sans PSRAM) → toute utilisation doit rester optionnelle (`heap_caps_malloc(MALLOC_CAP_SPIRAM)` + repli en SRAM interne / fonction réduite), jamais requise.
- **Protocole REPLY** : l'app n'ajoute `#<id> ` que si la caractéristique REPLY existe (ancien firmware → pas de préfixe). Toute nouvelle commande longue (tone, I2C, NVS) s'exécute dans `BleCmd`, jamais dans un callback Bluedroid.
- **LED (étude)** : WS2812/SK6812 via périphérique **RMT** (`espressif/led_strip`), 1 GPIO, CPU négligeable, insensible au BT ; 60 LED ≈ 1,8 ms/trame à 60 fps. Analyse audio dans le DSP (enveloppes graves/médiums/aigus + crête, déjà en partie présentes : `fBassEnv`, `fLimEnv`) publiée en atomiques → tâche LED cœur 0. Matériel : alim 5 V dédiée (jusqu'à 60 mA/LED, ex. 60 LED ≈ 1 A à 30 % ; pas de limite logicielle, 5 V sur `J_LED`), adaptateur de niveau 3,3→5 V (`74AHCT1G125`), 330 Ω série + 1000 µF. GPIO libres candidats à vérifier au schéma : `IO4`, `IO27`, `IO32`, `IO14` (éviter les strapping `IO2/12/15`). RMT présent sur ESP32 ; à vérifier sur ESP32-S31 (repli SPI possible).
- **Profils d'usine dupliqués** : `webapp-v2/src/sound/catalog.ts` (`FACTORY_PROFILES.values`) est une copie de `kPresets` (`main/params/dsp_params.cpp`) pour un affichage immédiat (démo incluse) et la détection du profil actif → modifier les deux ensemble.
- **Charges JSON BLE** : viser **≤ 509 octets** (Android négocie souvent MTU 512), pas seulement 514.
- **Node 20 & Capacitor** : conserver `@capacitor/*` et `@capacitor-community/bluetooth-le` en `^7` tant que Node est en `v20` (`@capacitor/cli` v9 exige Node `>= 24`).
- **Outil EasyEDA Pro** : CLI headless (`open --headless`, `invoke --code-file`) ; ne jamais écrire dans `hardware/` tant que la GUI a le projet ouvert. Autorouteur `ULTRA_FAST` : lit mal les pastilles TH des empreintes JLC (ELLIPSE w en mm) et les trous M3 → fills temporaires au net du pad avant routage. Il ignore le cuivre existant pour la connectivité (il vise la pastille, les amorces ne servent à rien). Les polygones `[x,y,'L',…]` doivent être fermés (1er point répété). Pours : `pourPriority` relu différent de la valeur écrite, vérifier que l'îlot AGND a bien un numéro plus petit que GND ; supprimer un pour laisse des enregistrements `POURED` orphelins (`format validate` → `REF_DANGLING`, lignes à retirer GUI fermée). USB-C : 2 trous de centrage NPTH (« Slot Region » en DRC) absents de `parts.json`. API : EasyEDA coupe les pistes aux jonctions en T (nouveaux ID) et refusionne les segments colinéaires après suppression ; une via recréée sous une piste existante peut rester « non connectée » → recréer la via puis ses pistes ; `getRatlines()` (paginé) est plus fiable que les « No Connection » du DRC.
- **API Source EasyEDA (`eda.sch_Source*`)** : éditer onglet fermé ; un groupe de fils = un `SW.add` (deux groupes qui se touchent bout à bout ne sont **pas** connectés sans broche/symbole) ; `waitForPersistReady({projectId})` avant de relire le fichier ; vérifier chaque lot par comparaison de netlist (`sch_Netlist.getNetlist('Protel2')`). Format de feuille : `SC.update({primitiveId: <cadre>, properties: {Width, Height, 'Page Size'}})` ; position des attributs = `SC.updateAttribute(x, y)` absolu (ne suivent pas un `SC.update` du composant) ; un symbole de masse posé pile sur une broche n'est pas connecté (amorce de fil requise) ; sous-symboles (AOP doubles) adressés par `primitiveId`, pas par désignateur. Outillage réutilisable : `hardware/EASYEDA_CLI_GUIDE.md`.
