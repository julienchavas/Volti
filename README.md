# Volti (A2DP-DSP) : Récepteur Bluetooth + Entrée Analogique (ES8388 / PCM) & Dynamic Bass Boost + EQ 3 Bandes (Faust)

Reproduction sur **ESP32** (et prêt pour **ESP32-S31**) de l'algorithme **Dynamic Bass Boost** de l'ADAU1701 sous **ESP-IDF natif** avec **Faust**, **`arduino-audio-tools`** (`FaustStream`, `I2SStream`) et **`ESP32-A2DP`** (`BluetoothA2DPSinkQueued`), avec **double entrée Bluetooth A2DP + AUX analogique** pilotée par un codec **ES8388** (ou un duo **PCM5102A + PCM1808** configurable), un **égaliseur 3 bandes**, un **mode anti-agression auditive à 3500 Hz** et un **volume général perceptuel**.

## Architecture du pipeline audio

```text
  Smartphone / PC (A2DP)                      Entrée Ligne / AUX Analogique
   (Core 0 - Bluedroid)                        (ES8388 ADC ou PCM1808)
            │                                             │
            ▼                                             ▼
  BluetoothA2DPSinkQueued                       AuxAudioTask (I2S RX DMA)
     (RingBuffer 32 Ko)                                   │
            │                                             │
            └──────────────▶ Sélecteur (auto / bt / aux) ◀┘
                                       │
                                       ▼ (Core 1 - Mutex DSP)
                         FaustStream<DynamicBassDSP>
                           ├── Passe-haut subsonique Butterworth 2e ordre
                           ├── Extraction graves mono + Enveloppe + AGC
                           ├── Synthèse harmoniques 2f / 3f + Passe-bande
                           ├── Égaliseur 3 bandes (120 Hz / 1 kHz / 6,5 kHz)
                           ├── Filtre Confort anti-agression (3500 Hz, Q=1,4)
                           └── Volume général (0..100%) + Limiteur stéréo
                                       │
                                       ▼
                         I2SStream TX (DMA Full-Duplex)
                                       │
                                       ▼
                     ES8388 DAC (OUT1/OUT2) ou PCM5102A
```

Les 4 interfaces de contrôle tournent sur le **Core 0** sans perturber l'audio :
1. **Console Série (USB/UART)** : réglages DSP, EQ, confort 3500 Hz, volume, source et registres ES8388
2. **BLE GATT + Tuner Web (`tools/web_tuner.html`)** : pilotage complet en direct sans couper l'A2DP
3. **4 Potentiomètres ADC1** : **Graves**, **Médiums**, **Aigus** (avec point milieu à `0 dB`) et **Volume général** (avec coupure franche à `0%`), lissage EMA et *soft-takeover*
4. **Bouton physique Source** (`GPIO 13`) : bascule `auto -> bt -> aux` par appui court

---

## Choix du codec dans `main/board_config.h`

| Mode (`BOARD_CODEC_TYPE`) | Description | Entrée AUX |
| :--- | :--- | :---: |
| **`BOARD_CODEC_ES8388`** *(défaut)* | Codec stéréo ES8388 (DAC + ADC + PGA + Volume matériel I2C) | Oui |
| **`BOARD_CODEC_PCM_I2S`** (`BOARD_PCM_ENABLE_ADC 1`) | DAC **PCM5102A** + ADC **PCM1808** en I2S full-duplex | Oui |
| **`BOARD_CODEC_PCM_I2S`** (`BOARD_PCM_ENABLE_ADC 0`) | DAC **PCM5102A** seul (sans MCLK) | Non |

---

## Câblage par défaut (`main/board_config.h`)

### 1. ES8388 (configuration par défaut)

| Signal ES8388 | GPIO ESP32 | Remarque |
| :--- | :---: | :--- |
| `MCLK` | **GPIO 0** | Insérer une résistance série **33–100 Ω** pour ne pas gêner le strapping de boot |
| `SCLK` / `BCK` | **GPIO 26** | Horloge bit I2S |
| `LRCK` / `WS` | **GPIO 25** | Horloge mot (Left/Right) |
| `DSDIN` (DAC in) | **GPIO 22** | Données ESP32 -> ES8388 |
| `ASDOUT` (ADC out) | **GPIO 27** | Données ES8388 -> ESP32 |
| `SDA` (I2C) | **GPIO 18** | Pull-up interne activé (4,7 kΩ externe conseillé si câbles longs) |
| `SCL` (I2C) | **GPIO 19** | Fréquence 100 kHz, adresse 7-bit `0x10` (`CE=GND`) |

> Si tu utilises **PCM5102A + PCM1808** (`BOARD_CODEC_PCM_I2S`), câble `BCK/WS/DOUT/DIN/MCLK` sur les mêmes GPIO (`26, 25, 22, 27, 0`) et relie `SCK` du PCM5102A à `GND` (ou à `MCLK` selon le module).

### 2. Bouton Source & Potentiomètres (ADC1 : Bass / Mid / Treble / Volume)

| Fonction | GPIO ESP32 | Canal / Remarque |
| :--- | :---: | :--- |
| Bouton `source next` | **GPIO 13** | Bouton poussoir vers `GND` (pull-up interne actif) |
| Potard **Graves** (`eq_bass`, 120 Hz) | **GPIO 34** | `ADC_CHANNEL_6` (±12 dB, zone morte centrale à `0 dB`) |
| Potard **Médiums** (`eq_mid`, 1 kHz) | **GPIO 35** | `ADC_CHANNEL_7` (±12 dB, zone morte centrale à `0 dB`) |
| Potard **Aigus** (`eq_treble`, 6,5 kHz) | **GPIO 32** | `ADC_CHANNEL_4` (±12 dB, zone morte centrale à `0 dB`) |
| Potard **Volume général** (`master_vol`) | **GPIO 33** | `ADC_CHANNEL_5` (`0..100 %` loi logarithmique/perceptuelle) |

Par sécurité, les potentiomètres sont désactivés au premier démarrage (`A2DP_DSP_POTS_DEFAULT_ACTIVE 0`). Une fois tes 4 potentiomètres linéaires de 10 kΩ câblés entre `GND` et `3,3 V`, active-les via `pots 1` puis `save`.

---

## Prérequis et compilation (ESP-IDF v5.2+ / v6.x)

1. Télécharger les composants `arduino-audio-tools` et `ESP32-A2DP` dans `components/` :
   ```bash
   ./scripts/fetch_components.sh
   ```
2. Charger l'environnement ESP-IDF puis compiler et flasher :
   ```bash
   idf.py set-target esp32
   idf.py build flash monitor
   ```

---

## Modifier le graphe DSP Faust

Le graphe source se trouve dans `dsp/dynamic_bass.dsp` et son C++ pré-compilé dans `main/dsp/dynamic_bass_dsp.h`.

- **Via Faust CLI** : `./dsp/compile_faust.sh`
- **Via Faust Web IDE** (`https://faustide.grame.fr/`) : exporter **Platform: `source`**, **Architecture: `cplusplus`** (classe `DynamicBassDSP`) vers `main/dsp/dynamic_bass_dsp.h`.

---

## Commandes Série & BLE GATT (`tools/web_tuner.html`)

Ouvrir `tools/web_tuner.html` dans **Chrome** ou **Edge**, cliquer sur **Connecter BLE** et sélectionner **`Volti`**.
Le Bluetooth Audio (A2DP) et le Bluetooth de configuration (BLE GATT) partagent exactement le même nom (modifiable depuis l'interface Web ou la commande `name`).

### Égaliseur, Confort 3500 Hz & Volume

| Commande | Action |
| :--- | :--- |
| `vol <0..100>` | Règle le volume général perceptuel (`0%` = silence total) |
| `comfort <0\|1\|on\|off>` | Active/coupe le filtre anti-agression auditive centré à 3500 Hz |
| `set eq_bass <-12..12>` | Gain Graves (Low-Shelf 120 Hz) en dB |
| `set eq_mid <-12..12>` | Gain Médiums (Bell 1 kHz) en dB |
| `set eq_treble <-12..12>` | Gain Aigus (High-Shelf 6,5 kHz) en dB |
| `set comfort_db <0..9>` | Profondeur d'atténuation du mode Confort (défaut `4,0 dB`) |
| `set comfort_freq <2500..5000>` | Fréquence ciblée par le filtre Confort (défaut `3500 Hz`) |
| `preset <flat\|small_spk\|bookshelf\|deep_club\|relax\|karaoke>` | Charge un profil (`relax` active le mode Confort 3500 Hz -5 dB ; `karaoke` règle mix & écho) |

### Source, Mixage Karaoké & Codec ES8388

| Commande | Action |
| :--- | :--- |
| `source <auto\|bt\|aux\|mix\|next>` | Mode source : `auto` (BT prioritaire, bascule AUX après 500 ms), `bt`, `aux` ou `mix` (BT + AUX simultanés) |
| `mix <bt_0..100> <aux_0..200>` | Règle les niveaux de mixage `bt_mix` (%) et `aux_mix` (%, jusqu'à +6 dB pour micro/voix) |
| `echo <mix_0..100> [ms_60..250]` | Active l'écho mono karaoké (`echo_mix` % et délai `echo_ms` ms) |
| `set mic_hpf <0\|1>` | Active/coupe le passe-haut voix 100 Hz sur AUX en mode `mix` |
| `codec_in <lin1\|lin2\|diff1\|diff2>` | Sélectionne l'entrée analogique de l'ES8388 |
| `codec_pga <0..24>` | Gain PGA d'entrée de l'ES8388 en dB (pas de 3 dB : 0, 3, ..., 24) |
| `codec_out <both\|out1\|out2>` | Active `OUT1+OUT2`, `OUT1` ou `OUT2` |
| `codec_vol <0..100>` | Volume matériel de sortie de l'ES8388 (en %) |
| `codec_mute <0\|1>` / `codec_micbias <0\|1>` | Mute matériel *soft-ramp* / alimentation MICBIAS |
| `pots <0\|1>` / `bypass <0\|1>` / `save` / `load` / `reset` | Potentiomètres, bypass DSP sans clic et NVS |
| `name <nouveau_nom>` | Change le nom Bluetooth (Audio A2DP + Config BLE, 1–24 car.) |

---

## Migration future vers ESP32-S31

1. Ajuster le brochage `CONFIG_IDF_TARGET_ESP32S31` dans `main/board_config.h` (sur ESP32-S31, `MCLK` peut être routé sur n'importe quel GPIO).
2. Vérifier `sdkconfig.defaults.esp32s31` sous ESP-IDF v6.1+.
3. Recompiler :
   ```bash
   rm -rf build sdkconfig
   idf.py set-target esp32s31
   idf.py build flash monitor
   ```
