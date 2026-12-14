<div align="center">
<img src="webapp-v2/public/logo.png" alt="Volti" width="80" />

# Volti

Enceinte Bluetooth à base d'ESP32 et de codec ES8388, avec un DSP maison et une application Android de réglage.
</div>

<div align="center">
<img src="docs/screens/listen.png" width="22%" alt="Écoute" />&nbsp;
<img src="docs/screens/sound.png" width="22%" alt="Son" />&nbsp;
<img src="docs/screens/karaoke.png" width="22%" alt="Karaoké" />&nbsp;
<img src="docs/screens/settings.png" width="22%" alt="Réglages" />
</div>

## Ce que ça fait

- Reçoit le son du téléphone en **Bluetooth A2DP** (SBC ou **AAC**) et affiche/contrôle la lecture via **AVRCP** (titre, pause, piste suivante, volume synchronisé).
- Accepte une **entrée analogique** (jack, RCA, XLR), seule ou mixée avec le Bluetooth (mode karaoké avec écho).
- Traite le son en temps réel sur l'ESP32 :
  - passe-haut subsonique ;
  - **graves psycho-acoustiques** : harmoniques 2f/3f dosées par une AGC, sur le principe du *Dynamic Bass Boost* de l'ADAU1701 ;
  - égaliseur 3 bandes ou paramétrique 15 bandes, plus un second banc 15 bandes pour la calibration de la pièce (import REW) ;
  - mode Confort (creux vers 3,5 kHz), loudness qui suit le volume, mode nuit (compresseur), voix claires et largeur stéréo (jusqu'au mono) ;
  - limiteur stéréo, puis filtre actif 2 voies Linkwitz-Riley 24 dB/oct avec délai d'alignement (sortie G = aigus, D = graves).
- Se règle depuis l'**application** en BLE, sans couper la musique. Tout est sauvegardé automatiquement dans l'enceinte.
- Pilote un **bandeau LED WS2812B** réactif au son et une **sortie DMX512** (12 projecteurs, lyres comprises).

## Dépôts et bibliothèques utilisés

| Projet | Usage |
| :-- | :-- |
| [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf) (Espressif) | Framework du firmware : Bluedroid (A2DP, AVRCP, BLE GATT), I2S, I2C, RMT, UART, ADC, NVS |
| [ESP32-A2DP](https://github.com/pschatzmann/ESP32-A2DP) (Phil Schatzmann) | Récepteur A2DP avec file d'attente (`BluetoothA2DPSinkQueued`) et AVRCP |
| [arduino-audio-tools](https://github.com/pschatzmann/arduino-audio-tools) (Phil Schatzmann) | Sortie I2S (`I2SStream`) et intégration du DSP dans le flux audio (`FaustStream`) |
| [codec-sbc](https://github.com/pschatzmann/codec-sbc) et [codec-helix](https://github.com/pschatzmann/codec-helix) (Phil Schatzmann) | Décodage SBC et AAC du flux Bluetooth (mode « codec externe » d'ESP-IDF) |
| [Faust](https://faust.grame.fr/) (GRAME) | Prototype initial du DSP (`dsp/`) ; le DSP actuel est réécrit à la main en C++, avec la même interface |
| [Preact](https://preactjs.com/) + [Vite](https://vitejs.dev/) + TypeScript | Application |
| [Capacitor 7](https://capacitorjs.com/) | Empaquetage Android de l'application |
| [@capacitor-community/bluetooth-le](https://github.com/capacitor-community/bluetooth-le) | BLE natif sur Android |
| [vite-plugin-pwa](https://github.com/vite-pwa/vite-plugin-pwa) | Version web installable (PWA) |
| [EasyEDA Pro](https://easyeda.com/) | Schémas et PCB |

Le driver ES8388 (`main/audio/es8388_driver.cpp`), le DSP (`main/dsp/dynamic_bass_dsp.h`), les effets LED et le contrôleur DMX sont écrits pour ce projet.

`ESP32-A2DP`, `arduino-audio-tools`, `codec-sbc` et `codec-helix` ne sont pas versionnés ici : `scripts/fetch_components.sh` les clone dans `components/`.

## Compiler le firmware

```bash
./scripts/fetch_components.sh            # clone les 4 bibliothèques tierces
source ~/esp/esp-idf/export.sh           # ESP-IDF v6.1.1
idf.py set-target esp32
idf.py build
idf.py -p /dev/ttyUSB0 -b 460800 flash monitor
```

Le firmware vise aussi l'**ESP32-S31** (brochage dans `main/board_config.h`) :
`rm -rf build sdkconfig && idf.py set-target esp32s31 && idf.py build`.

## Compiler l'application

```bash
cd webapp-v2
npm install
npm run dev          # http://localhost:5174 — ajouter ?demo pour tester sans enceinte
npm run apk:debug    # APK Android (JDK 21 + SDK 35) → android/app/build/outputs/apk/debug/
```

`webapp/` est l'ancienne application (v1), conservée mais plus maintenue.

## Matériel

Prototype actuel : module `ESP32-WROVER-IE`, codec `ES8388` (I2S 44,1 kHz / 16 bits), 3 potentiomètres d'égaliseur.

| Signal | GPIO | | Signal | GPIO |
| :-- | :-: | - | :-- | :-: |
| I2S MCLK / BCK / WS | 0 / 5 / 25 | | I2C SDA / SCL | 18 / 23 |
| I2S DOUT / DIN | 26 / 35 | | Potards graves / médiums / aigus | 13 / 39 / 36 |
| Bandeau WS2812B | 27 | | DMX512 TX (UART2) | 32 |

La V2 est découpée en 4 cartes (EasyEDA Pro, `hardware/Volti/`) : `Volti_Core` (ESP32, alim 6–48 V ou USB-C, codec), `Volti_Ext_Audio`, `Volti_Ext_Pots` et `Volti_Ext_DMX` (RS-485 isolé). Elle est sélectionnée avec `BOARD_VOLTI_REV 2`. Nomenclature : `hardware/Volti/V2_BOM_SPEC.md`.

## Pilotage

Les mêmes commandes texte passent par la console série (115 200 bauds) et par BLE. `help` donne la liste complète. Exemples :

```text
preset bookshelf        set eq_bass 3          source mix
comfort on              eqmode peq15           avol 40
led mode vu             dmx on                 name Salon
```

Service BLE `a2d00001-5a3c-4f2e-9b10-1234567890ab` :

| Caractéristique | UUID | Contenu |
| :-- | :-- | :-- |
| CMD | `a2d00002-…` | Commandes texte |
| STATE | `a2d00003-…` | Les 25 paramètres DSP en JSON |
| CAL / PEQ | `a2d00004-…` / `a2d00005-…` | Bancs 15 bandes calibration / utilisateur |
| MEDIA | `a2d00006-…` | Piste en cours et volume du téléphone |
| REPLY | `a2d00007-…` | Réponses aux commandes |
| LED / DMX | `a2d00008-…` / `a2d00009-…` | État du bandeau et des projecteurs |
| OTA | `a2d0000a-…` | Mise à jour par Bluetooth *(prévue, cf. [`docs/OTA.md`](docs/OTA.md))* |

## Arborescence

```text
main/          firmware (audio, dsp, params, control, led)
components/    ESP32-A2DP, arduino-audio-tools, codec-sbc, codec-helix (clonés par scripts/)
webapp-v2/     application actuelle
webapp/        application v1 (gelée)
hardware/      schémas et PCB EasyEDA Pro
docs/          captures, contrat de mise à jour OTA
tools/         outil web de réglage, générateur de manifeste de release
dsp/           prototype Faust (référence uniquement)
```

## État et suite

Fonctionnel sur le prototype : A2DP/AVRCP, DSP complet, karaoké, application v2.
Écrit mais pas encore validé sur la carte : bandeau LED, DMX, gestion de l'alimentation V2.
À venir : mise à jour OTA, profils stockés dans l'enceinte, calibration au micro du téléphone, sécurité BLE.

Le détail est dans [`CONTEXT.md`](CONTEXT.md), et les règles de travail dans [`AGENTS.md`](AGENTS.md).
