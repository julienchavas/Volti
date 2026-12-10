<div align="center">

<img src="webapp-v2/public/logo.png" alt="Volti" width="96" />

# V O L T I

**Enceinte Bluetooth à DSP embarqué, graves psycho-acoustiques et application compagnon**

<sub>ESP32 · ES8388 · A2DP + AVRCP · BLE GATT · DSP C++ temps réel · Preact + Capacitor</sub>

<br />

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v6.1.1-e2b857?style=flat-square&labelColor=12141a)
![Cible](https://img.shields.io/badge/cible-ESP32%20%7C%20ESP32--S31-e2b857?style=flat-square&labelColor=12141a)
![Audio](https://img.shields.io/badge/audio-44%2C1%20kHz%20%C2%B7%2016%20bits-10b981?style=flat-square&labelColor=12141a)
![DSP](https://img.shields.io/badge/DSP-Dynamic%20Bass%20%C2%B7%20AGC-38bdf8?style=flat-square&labelColor=12141a)
![App](https://img.shields.io/badge/app-Android%20%7C%20PWA-8a93a6?style=flat-square&labelColor=12141a)

</div>

---

Volti transforme un **ESP32** et un codec **ES8388** en enceinte complète.
Il reçoit le son du téléphone en **Bluetooth A2DP** et accepte une **entrée analogique** (jack, RCA, XLR). Un **DSP maison** traite le signal en temps réel, et une **application mobile** pilote le tout en BLE sans jamais couper la musique.

Au cœur de l'enceinte se trouve un moteur de **graves dynamiques psycho-acoustiques**, inspiré du *Dynamic Bass Boost* de l'ADAU1701. Il synthétise les harmoniques 2f et 3f des graves, et une **AGC** dose l'effet selon le niveau. Résultat : une petite enceinte donne l'illusion de graves qu'elle ne peut pas reproduire physiquement, sans saturer à fort volume.

<div align="center">
<img src="docs/screens/listen.png" width="22%" alt="Écoute" />&nbsp;
<img src="docs/screens/sound.png" width="22%" alt="Son" />&nbsp;
<img src="docs/screens/karaoke.png" width="22%" alt="Karaoké" />&nbsp;
<img src="docs/screens/settings.png" width="22%" alt="Réglages" />
<br /><sub>Application v2 : Écoute · Son · Karaoké · Réglages</sub>
</div>

---

## Sommaire

- [Points forts](#points-forts)
- [Architecture](#architecture)
- [Chaîne DSP](#chaîne-dsp)
- [Matériel](#matériel)
- [Application compagnon](#application-compagnon)
- [Protocole BLE](#protocole-ble)
- [Console & commandes](#console--commandes)
- [Éclairage : LED & DMX512](#éclairage--led--dmx512)
- [Compiler & flasher](#compiler--flasher)
- [Arborescence](#arborescence)
- [Feuille de route](#feuille-de-route)
- [Règles du dépôt](#règles-du-dépôt)

---

## Points forts

| | Fonction | Détail |
| :-: | :-- | :-- |
| 🔊 | **Graves dynamiques** | Harmoniques 2f / 3f et AGC (seuil, ratio, attaque, relâche). 6 modes prêts à l'emploi et un réglage libre en mode Expert. |
| 🎚️ | **Double égaliseur** | EQ 3 bandes (120 Hz / 1 kHz / 6,5 kHz), ou EQ paramétrique 15 bandes `PK` / `LS` / `HS` |
| 📐 | **Calibration de la pièce** | Second banc de 15 bandes, importé depuis un fichier REW `.txt` |
| 😌 | **Mode Confort** | Creux réglable vers 3,5 kHz (2,5 à 5 kHz, 0 à 9 dB) pour réduire la fatigue d'écoute |
| 🎤 | **Karaoké** | Mixage BT + AUX simultané, passe-haut voix 100 Hz, écho mono (60 à 250 ms), AUX jusqu'à +6 dB |
| 📱 | **AVRCP** | Titre, artiste, album, progression, lecture / pause / piste suivante. Volume synchronisé avec le téléphone. |
| 🔁 | **Sources** | `auto` (BT prioritaire, bascule sur AUX après 500 ms), `bt`, `aux` ou `mix` |
| 🛡️ | **Protection** | Passe-haut subsonique, limiteur stéréo avec `softCeil`, bypass DSP sans clic |
| 💾 | **Mémoire** | Sauvegarde NVS automatique 5 s après chaque changement, 6 profils d'usine |
| 💡 | **Éclairage** | Bandeau WS2812B réactif au son (8 modes) et sortie DMX512 pour projecteurs *(en cours)* |
| 🎛️ | **Commandes physiques** | 3 potentiomètres EQ avec *soft-takeover* et volume analogique en sortie |

---

## Architecture

```mermaid
flowchart LR
    subgraph IN[Entrées]
        BT[📱 Téléphone<br/>A2DP + AVRCP]
        AUX[🎸 Jack / RCA / XLR<br/>ES8388 ADC]
    end

    subgraph C0[Cœur 0 · contrôle]
        BLE[BLE GATT<br/>9 caractéristiques]
        CLI[Console série<br/>115 200 bauds]
        NVS[(NVS<br/>sauvegarde auto)]
        LED[LED RMT<br/>WS2812B]
        DMX[DMX512<br/>UART RS-485]
    end

    subgraph C1[Cœur 1 · audio]
        SEL{Sélecteur<br/>auto · bt · aux · mix}
        DSP[Moteur DSP<br/>Volti]
        MET[/Métriques<br/>graves · médiums · aigus · crête/]
    end

    POTS[🎛️ Potards EQ] --> C1
    BT -->|RingBuffer 32 Ko| SEL
    AUX -->|I2S RX DMA| SEL
    SEL --> DSP --> OUT[🔈 ES8388 DAC<br/>LOUT1 / ROUT1]
    DSP -.atomiques.-> MET -.-> LED & DMX
    APP[📲 App Volti] <-->|BLE| BLE
    BLE & CLI --> DSP
    DSP --> NVS
```

- **Cœur 1 : audio.** Pipeline A2DP / AUX et DSP protégé par mutex. DMA I2S full-duplex (`6 × 256`), paquets A2DP de 2048 octets.
- **Cœur 0 : contrôle.** Bluedroid, file de commandes BLE `BleCmd`, sauvegarde auto, LED et DMX. Aucune commande longue ne s'exécute dans un callback Bluedroid.
- **Sans verrou entre les deux cœurs.** Le DSP publie ses enveloppes audio en atomiques, que les effets lumineux lisent.

---

## Chaîne DSP

Le moteur est écrit à la main en C++ dans [`main/dsp/dynamic_bass_dsp.h`](main/dsp/dynamic_bass_dsp.h).
Le fichier Faust `dsp/dynamic_bass.dsp` ne sert plus que de référence historique.

```text
 Bluetooth ─┐
            ├─► Passe-haut subsonique (Butterworth 2ᵉ ordre, sub_freq)
            │     └─► Graves dynamiques
            │           ├─ extraction graves mono (bass_freq)
            │           ├─ enveloppe + AGC (dyn_thresh, dyn_ratio, att_ms, rel_ms)
            │           └─ synthèse harmoniques 2f/3f + passe-bande (harm_drive, harm_mix, harm_lo, harm_hi)
            │     └─► Calibration pièce · 15 bandes PK/LS/HS (banc « cal »)
            │     └─► Égaliseur utilisateur · 3 bandes ou 15 bandes (banc « eq »)
            │     └─► Confort (comfort_freq, comfort_db)
 AUX ───────┤  (contourne les graves dynamiques)
            │     └─► passe-haut voix 100 Hz (mic_hpf) · écho mono (echo_mix, echo_ms)
            └─► Mix (bt_mix 0–100 %, aux_mix 0–200 %)
                  └─► Volume perceptuel (master_vol) → gain de sortie (out_gain) → Limiteur stéréo + softCeil
```

<details>
<summary><b>Les 25 paramètres (ordre du firmware)</b></summary>

| # | Clé | Rôle | | # | Clé | Rôle |
| -: | :-- | :-- | - | -: | :-- | :-- |
| 0 | `bypass` | Bypass DSP sans clic | | 13 | `eq_bass` | EQ 120 Hz (±12 dB) |
| 1 | `sub_freq` | Passe-haut subsonique | | 14 | `eq_mid` | EQ 1 kHz (±12 dB) |
| 2 | `bass_freq` | Coupure d'extraction des graves | | 15 | `eq_treble` | EQ 6,5 kHz (±12 dB) |
| 3 | `bass_gain` | Gain des graves | | 16 | `comfort` | Mode Confort on/off |
| 4 | `harm_drive` | Saturation du générateur d'harmoniques | | 17 | `comfort_db` | Profondeur du creux (0–9 dB) |
| 5 | `harm_mix` | Dosage des harmoniques | | 18 | `comfort_freq` | Centre du creux (2,5–5 kHz) |
| 6 | `harm_lo` | Passe-bande bas des harmoniques | | 19 | `master_vol` | Plafond de volume DSP |
| 7 | `harm_hi` | Passe-bande haut des harmoniques | | 20 | `bt_mix` | Niveau BT en mode mix |
| 8 | `dyn_thresh` | Seuil de l'AGC | | 21 | `aux_mix` | Niveau AUX (jusqu'à 200 %) |
| 9 | `dyn_ratio` | Taux de l'AGC | | 22 | `mic_hpf` | Passe-haut voix |
| 10 | `att_ms` | Attaque de l'AGC | | 23 | `echo_mix` | Dosage de l'écho |
| 11 | `rel_ms` | Relâche de l'AGC | | 24 | `echo_ms` | Délai de l'écho |
| 12 | `out_gain` | Gain de sortie | | | | |

L'état complet tient dans une seule notification BLE (≤ 509 octets).

</details>

### Profils d'usine

| Profil | Commande | Caractère |
| :-- | :-- | :-- |
| **Neutre** | `preset flat` | Aucun traitement de graves, courbe plate |
| **Salon** | `preset bookshelf` | Graves généreux et naturels pour enceinte d'étagère |
| **Compact** | `preset small_spk` | Harmoniques poussées pour petits haut-parleurs |
| **Club** | `preset deep_club` | Graves profonds, aigus ouverts |
| **Doux** | `preset relax` | Confort activé (−5 dB), aigus adoucis |
| **Karaoké** | `preset karaoke` | Musique à 75 %, micro à 120 %, écho 28 % / 165 ms |

Les profils conservent le volume. Seul `karaoke` modifie le mixage et l'écho.

---

## Matériel

### Carte `Volti_MB`

- **Module** : `ESP32-WROVER-IE-N4R8` (4 Mo de flash, 8 Mo de PSRAM non requise). Le firmware est prêt pour la migration vers l'**ESP32-S31**.
- **Codec** : `ES8388` en I2S full-duplex, 44,1 kHz, 16 bits stéréo. Adresse I2C `0x10`, avec repli automatique sur `0x11`.
- **Entrées** : jack et RCA sur `LIN1/RIN1`, XLR sur `LIN2/RIN2`, avec liaison AC de 10 µF.
- **Sortie** : `LOUT1/ROUT1`, suivie du volume analogique `RJ1`.
- **Alimentation** : module buck `TPSM365R6` (600 mA). Le proto actuel porte encore un `TPSM365R3` sous-dimensionné.

| Signal | GPIO ESP32 | | Signal | GPIO ESP32 |
| :-- | :-: | - | :-- | :-: |
| I2S `MCLK` | **0** *(33–100 Ω série conseillés)* | | I2C `SDA` | **18** |
| I2S `BCK` | **5** | | I2C `SCL` | **23** |
| I2S `WS` | **25** | | Potard Graves | **13** *(ADC2)* |
| I2S `DOUT` → DSDIN | **26** | | Potard Médiums | **39** *(ADC1)* |
| I2S `DIN` ← ASDOUT | **35** | | Potard Aigus | **36** *(ADC1)* |
| Bandeau WS2812B | **27** | | DMX512 TX | **32** *(UART2)* |

Le brochage ESP32-S31 et l'option codec `PCM5102A` + `PCM1808` (`BOARD_CODEC_PCM_I2S`) se trouvent dans [`main/board_config.h`](main/board_config.h).

### Schémas (EasyEDA Pro V3)

Les sources sont dans [`hardware/Volti/`](hardware/Volti/) (`.eprj3`, `sch/`, `pcb/`), et un export PDF est disponible dans [`hardware/SCH_Schematic1_2026-12-07.pdf`](hardware/SCH_Schematic1_2026-12-07.pdf).
Feuilles : `Alimentation`, `ESP32`, `Codec es8388`, `xlrrcajack`, `P8`.

> **Validation oscilloscope** : `tone 440 3000` à −6 dBFS donne **1,3 Vpp** avec `codec_vol 91` (0 dB) et **2,2 Vpp** avec `codec_vol 100`, autour de VMID = 1,5 V.

---

## Application compagnon

### v2 : [`webapp-v2/`](webapp-v2/) *(application maintenue)*

L'application est écrite en Preact, TypeScript et Vite, et empaquetée pour Android avec Capacitor 7 (`com.volti.app`).
Elle reprend l'esprit des applications audio haut de gamme : interface sombre et mate, l'or réservé à ce qui est actif, et une molette de volume comme pièce signature.
La charte complète est dans [`webapp-v2/CG_Volti.md`](webapp-v2/CG_Volti.md).

| Onglet | Contenu |
| :-- | :-- |
| **Écoute** | Molette de volume (synchronisée AVRCP), lecteur, choix de la source, profil et graves en sélecteurs compacts, Confort. Un bouton **« Maintenir pour comparer »** coupe le DSP tant qu'on appuie. |
| **Son** | Courbe de réponse en direct (EQ, poche Confort, enveloppe des graves en pointillés bleus), faders 3 bandes ou éditeur 15 bandes, graves dynamiques, profils personnels |
| **Karaoké** | Mixage musique / micro, écho, filtre anti-pop. En mode Expert : entrée codec, gain PGA, MICBIAS. |
| **Réglages** | Nom de l'enceinte, potentiomètres, lumières. En **mode Expert** : limites de niveau, calibration REW, moteur de graves, codec, console. |

Des emplacements **« Bientôt »** sont déjà prévus pour les fonctions futures : assistant de première connexion, calibration au micro, loudness, profils par source, partage QR, OTA, multi-Volti…

```bash
cd webapp-v2
npm install
npm run dev               # http://localhost:5174  (?demo = sans enceinte)
npm run build             # tsc + vite → dist/
npm run apk:debug         # build + cap sync + Gradle → android/app/build/outputs/apk/debug/
```

> Prérequis Android : JDK 21 et SDK 35 (`JAVA_HOME=/chemin/jdk-21 npm run apk:debug`).

### v1 : [`webapp/`](webapp/) *(gelée)*

C'est la première application (`com.volti.dsp`). Elle reste fonctionnelle, mais n'évolue plus.
L'outil de diagnostic [`tools/web_tuner.html`](tools/web_tuner.html) fonctionne directement dans Chrome ou Edge via Web Bluetooth.

---

## Protocole BLE

Le service porte l'UUID `a2d00001-5a3c-4f2e-9b10-1234567890ab`, avec un MTU de 517.
L'A2DP et le BLE partagent le même nom d'appareil (`Volti` par défaut, modifiable avec `name`).

| Caractéristique | UUID | Propriétés | Contenu |
| :-- | :-- | :-- | :-- |
| `CMD` | `a2d00002-…` | Write | Commandes texte (mêmes que la console). Préfixe optionnel `#<id>` |
| `STATE` | `a2d00003-…` | Read / Notify | JSON des 25 paramètres et de l'état (≤ 509 o) |
| `CAL` | `a2d00004-…` | Read | Banc de calibration REW (15 bandes) |
| `PEQ` | `a2d00005-…` | Read | Banc EQ utilisateur (15 bandes) |
| `MEDIA` | `a2d00006-…` | Read / Notify | Piste AVRCP, position, volume téléphone `v` |
| `REPLY` | `a2d00007-…` | Read / Notify | Réponses `"<ack>,<id>,<ok>,<part>,<count>\n<texte>"`, découpées en UTF-8 |
| `LED` | `a2d00008-…` | Read / Notify | `{"m","br","c","spd","sens","n","st","max"}` |
| `DMX` | `a2d00009-…` | Read / Notify | Configuration DMX512 et projecteurs *(en cours)* |

Les commandes BLE passent par une file (`BleCmd`, cœur 0) et ne bloquent jamais la pile Bluetooth.
Les anciens firmwares sans `REPLY` restent compatibles.

---

## Console & commandes

Les commandes sont les mêmes sur le port série (115 200 bauds) et sur la caractéristique BLE `CMD`. Tape `help` pour la liste complète.

<details open>
<summary><b>Son & égaliseur</b></summary>

| Commande | Action |
| :-- | :-- |
| `set <clé> <valeur>` | Règle l'un des 25 paramètres (ex. `set eq_bass 3`) |
| `preset <flat\|small_spk\|bookshelf\|deep_club\|relax\|karaoke>` | Charge un profil d'usine |
| `vol <0..100>` | Plafond de volume DSP (`master_vol`) |
| `avol [0..100]` | Volume AVRCP, synchronisé avec le téléphone |
| `comfort <on\|off>` | Mode Confort |
| `bypass <0\|1>` | Contourne le DSP |
| `eqmode <simple\|peq15>` | Choisit l'égaliseur 3 bandes ou paramétrique 15 bandes |
| `peq …` / `cal …` / `peq_reset` / `peq_list` | Édite les bancs 15 bandes utilisateur et calibration |

</details>

<details>
<summary><b>Sources, mixage & karaoké</b></summary>

| Commande | Action |
| :-- | :-- |
| `source <auto\|bt\|aux\|mix\|next>` | Sélection de la source |
| `mix <bt 0..100> <aux 0..200>` | Niveaux du mode mix |
| `echo <mix 0..100> [ms 60..250]` | Écho mono |
| `set mic_hpf <0\|1>` | Passe-haut voix 100 Hz |
| `media [play\|pause\|toggle\|next\|prev\|stop]` | Contrôle du lecteur. Sans argument : infos de la piste |

</details>

<details>
<summary><b>Codec ES8388</b></summary>

| Commande | Action |
| :-- | :-- |
| `codec_in <lin1\|lin2\|diff1\|diff2>` | Entrée analogique |
| `codec_pga <0..24>` | Gain d'entrée par pas de 3 dB |
| `codec_out <both\|out1\|out2>` | Sorties actives |
| `codec_vol <0..100>` | Volume matériel (85 % ≈ 0 dB) |
| `codec_mute <0\|1>` / `codec_micbias <0\|1>` | Mute avec rampe douce / alimentation micro |
| `regs` | Dump des registres |

</details>

<details>
<summary><b>Système & diagnostic</b></summary>

| Commande | Action |
| :-- | :-- |
| `name <nom>` | Renomme l'enceinte (A2DP + BLE, 1 à 24 caractères) |
| `pots <0\|1>` | Active ou désactive les potentiomètres |
| `save` / `load` / `reset` | Sauvegarde NVS (de toute façon automatique après 5 s) / rechargement / retour usine |
| `btmode <dual\|classic>` | Mode Bluetooth |
| `tone [freq] [ms]` | Génère une sinusoïde de test |
| `reboot` | Redémarre l'enceinte |

</details>

---

## Éclairage : LED & DMX512

### Bandeau WS2812B *(firmware compilé et testé sur hôte, à valider sur carte)*

- **Pilotage** : RMT natif ESP-IDF à 10 MHz, ordre GRB, gamma 2.2. Jusqu'à 120 LED (24 par défaut, luminosité 30 %).
- **Modes** : `off`, `status`, `solid`, `breath`, `pulse`, `vu`, `spectrum`, `rainbow`. Les modes réactifs lisent les enveloppes graves, médiums, aigus et crête du DSP.
- **Commandes** : `led on|off|reset`, `led mode <nom>`, `led bri`, `led color <#RRGGBB>`, `led speed`, `led sens`, `led count`, `led status`.
- **Câblage conseillé** : alimentation 5 V dédiée, adaptateur de niveau `74AHCT1G125`, 330 Ω en série et 1000 µF sur l'alimentation.

### DMX512-A *(en cours de développement)*

- **Sortie** : UART2 sur `GPIO 32`, vers un transceiver RS-485 isolé (`ADM2587E` / `SP3485`).
- **Projecteurs** : jusqu'à 12, avec profils `Dim`, `RGB`, `RGBW`, `RGBWA`, variantes avec dimmer et strobe, et lyres 9 et 11 canaux.
- **Rôles** : chaque projecteur suit la musique selon un rôle (`all`, `bass`, `mid`, `high`, `left`, `right`, `segment`).
- **Mouvements des lyres** : `static`, `sweep`, `circle`, `fig8` ou `beat`.

---

## Compiler & flasher

```bash
# 1. Composants externes (arduino-audio-tools, ESP32-A2DP) → components/
./scripts/fetch_components.sh

# 2. Environnement ESP-IDF v6.1.1
source ~/esp/esp-idf/export.sh
idf.py set-target esp32

# 3. Build, taille, flash et console
idf.py build && idf.py size
idf.py -p /dev/ttyUSB0 -b 460800 flash monitor     # quitter le monitor : Ctrl+]
```

| Ressource | Mesure |
| :-- | :-- |
| Binaire `a2dp_dsp.bin` (avec LED) | `0x123300` octets, 55 % de la partition app libre |
| DRAM statique | 70,5 Ko / 124,6 Ko (56,6 %) |
| Tas libre après démarrage | ≈ 35,6 Ko (minimum observé ≈ 27,5 Ko) |
| Table de partitions | `nvs` 24 Ko · `phy_init` 4 Ko · `factory` 2,5 Mo |

**Migration ESP32-S31** : adapter le bloc `CONFIG_IDF_TARGET_ESP32S31` de `board_config.h`, puis lancer :

```bash
rm -rf build sdkconfig && idf.py set-target esp32s31 && idf.py build
```

---

## Arborescence

```text
A2DP-DSP/
├── main/                      Firmware ESP-IDF (C++17)
│   ├── audio/                 Pipeline A2DP/AUX, AVRCP, driver ES8388
│   ├── dsp/                   Moteur DSP Volti, types PEQ
│   ├── params/                25 paramètres, profils, NVS, interpréteur de commandes
│   ├── control/               Serveur BLE GATT, potentiomètres
│   ├── led/                   Bandeau WS2812B (RMT) et DMX512
│   └── board_config.h         Brochage et options de carte (ESP32 / ESP32-S31)
├── components/                arduino-audio-tools, ESP32-A2DP (via scripts/)
├── webapp-v2/                 Application v2 (Preact + Capacitor), charte CG_Volti.md
├── webapp/                    Application v1 (gelée)
├── tools/web_tuner.html       Outil de réglage Web Bluetooth
├── hardware/                  Schémas et PCB EasyEDA Pro V3, export PDF
├── dsp/                       Référence Faust historique (ne pas régénérer)
├── docs/screens/              Captures de l'application
├── CONTEXT.md                 État d'avancement détaillé et TODO
└── AGENTS.md                  Règles de travail du dépôt
```

---

## Feuille de route

**Matériel**
- [ ] Stabiliser l'alimentation du proto (condensateur sur le 3V3, `TPSM365R6`)
- [ ] Schéma V1.1 : AOP en mono-alimentation 3,3 V, entrée 5 à 48 V, résistances CC sur l'USB-C, résistance série sur `MCLK`
- [ ] Option d'assemblage pour le volume analogique `RJ1`

**Firmware**
- [x] A2DP + AVRCP, DSP, double PEQ 15 bandes, karaoké, sauvegarde auto
- [x] Bandeau LED réactif
- [ ] DMX512 *(en cours)*
- [ ] Profils stockés dans l'enceinte
- [ ] Mise à jour OTA par BLE
- [ ] Sécurité BLE (appairage sécurisé ou PIN)

**Application**
- [x] Application v2 : écoute, son, karaoké, réglages, mode Expert
- [ ] Assistant de première connexion, page Lumières et DMX
- [ ] Calibration automatique au micro du téléphone
- [ ] Loudness, indicateurs en direct, partage QR, profils par source, multi-Volti
- [ ] Karaoké avancé : suppression de voix, ducking, anti-larsen

Le détail et l'état exact de chaque point sont dans [`CONTEXT.md`](CONTEXT.md).

---

## Règles du dépôt

- **Avant d'intervenir** : lire [`AGENTS.md`](AGENTS.md) et [`CONTEXT.md`](CONTEXT.md). Mettre à jour `CONTEXT.md` à la fin de chaque tâche.
- **Ne jamais commiter** `build/`, `sdkconfig` ou `managed_components/`.
- **Compatibilité** : préserver `esp32` et `esp32s31`.
- **Taille des JSON BLE** : chaque charge utile reste ≤ 509 octets.
- **Profils dupliqués** : les profils d'usine existent dans `kPresets` (`dsp_params.cpp`) et dans `webapp-v2/src/sound/catalog.ts`. Il faut modifier les deux ensemble.
- **Fichier protégé** : `hardware/Volti/sch/Schematic1/Alimentation.esch2` ne se modifie qu'avec un accord explicite.

<div align="center">
<br />
<sub><b>VOLTI</b> · conçu et assemblé à la main · ESP32 + ES8388</sub>
</div>
