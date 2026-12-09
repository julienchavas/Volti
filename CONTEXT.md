# CONTEXT.md — État d'avancement du projet Volti (`A2DP-DSP`)

- **Dernière mise à jour** : `2026-12-09`
- **Branche** : `main` (base `b52dbd5`)
- **Plateforme** : Firmware C++ natif **ESP-IDF v6.1.1** pour `ESP32` (`ESP32-WROVER-IE-N4R8`, carte custom `Volti_MB`), prêt pour migration `ESP32-S31`.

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
- **Vérifications récentes (`2026-12-08`)** :
  - Tests unitaires DSP hôte (`g++ -std=c++17 -O2 -Wall -Wextra -Werror`) : **PASS**.
  - Build ESP-IDF v6.1.1 (`idf.py build && idf.py size`) : **OK** (`a2dp_dsp.bin` = `0x117450` octets, 56 % libre en partition app ; DRAM statique = `68 983 / 124 580` octets, 55,37 %).

### Hardware EasyEDA Pro V3 (`hardware/Volti/sch/Schematic1/`)
- **Corrections appliquées (hors `Alimentation.esch2`)** :
  - `ESP32.esch2` : `BASS` déplacé de `IO13` → `IO34`, `Q5` (C→`EN`, E→`RTS`), ajout `C283`/`C284` (`100 nF`).
  - `Codec es8388.esch2` : `DGND` relié à `GND`, suppression `R733`, `R706`/`R711`/`R707`/`R708` → `0 Ω`, `R729`/`R730` → `10 kΩ`, ajout liaison AC `C285`–`C290` (`10 µF`) séparant `LIN1/RIN1` (Jack/RCA) et `LIN2/RIN2` (XLR) + découplage `LOUT1/ROUT1`.
  - `xlrrcajack.esch2` : `U41.2` séparé sur `IN_XLR_L`/`IN_XLR_R`, `U42` routé après `RJ1` + `R738` (`100 kΩ`).
  - `P8.esch2` : brochage TRS `PS1` corrigé (`S=AGND`, `R=IN_R_2`, `T=IN_L_2`).
- **Diagnostic alimentation proto actuel** : brownouts au boot causés par le montage d'un **`TPSM365R3` (300 mA)** au lieu du **`TPSM365R6` (600 mA)** pin-à-pin compatible (avec le module ±15 V `A0315S-2WR3`).

## 3. TODO prioritaire

- [ ] **Flasher & tester `source mix` sur `/dev/ttyUSB0`** : fermer `idf.py monitor` (`Ctrl+]`), exécuter `idf.py -p /dev/ttyUSB0 -b 460800 flash monitor`, puis tester `source mix` et `preset karaoke` avec Bluetooth + entrée micro/AUX.
- [ ] **Stabiliser l'alim du proto actuel** : ajouter un condensateur `220–470 µF` faible ESR sur `3V3` et/ou remplacer `TPSM365R3` par `TPSM365R6`.
- [ ] **Refonte schéma V1.1 (`Alimentation.esch2`)** *(attendre accord explicite avant modification)* :
  - Supprimer `A0315S-2WR3` (±15 V) et passer les AOP en mono-alimentation `A3V3` rail-to-rail (`TLV9062`/`OPA2376`).
  - Valider l'alimentation `5 V – 48 V` (`TPSM365R6` / buck 65 V) + trancher le besoin éventuel sur pile/1S Li-ion (`3,3–4,2 V`, buck-boost ou LDO dédié).
  - Ajouter résistances `5,1 kΩ` sur USB-C `CC1`/`CC2` et résistance série `33–100 Ω` sur `IO0` (`MCLK`).
- [ ] **Finir validation proto** : tester les 3 potentiomètres EQ physiques et ajuster si besoin `BOARD_ES8388_DEFAULT_VOL` (actuellement `85 %` vs `91 %` pour `0 dB`).
- [ ] **Vérifier le dossier non suivi `webapp/`** : tous ses fichiers sont actuellement vides (`0 octet`, probable synchro incomplète) — décider s'il faut le compléter ou le supprimer.

## 4. Commandes rapides

```bash
# Build & taille (ESP-IDF v6.1.1 Linux)
source /home/jch/esp/esp-idf/export.sh
idf.py build && idf.py size

# Flash & console (libérer d'abord le port avec Ctrl+] si monitor actif)
idf.py -p /dev/ttyUSB0 -b 460800 flash monitor
```

## 5. Pièges & invariants à respecter

- **BLE JSON** : la charge utile `toJson()` (25 paramètres) doit rester **`<= 514` octets** (MTU `517 - 3`).
- **Schéma `.esch2` EasyEDA Pro V3** : chaque ligne finit par `|` **sauf la dernière ligne** (aucun `|` ni `\n` final).
- **Ne pas modifier** `hardware/Volti/sch/Schematic1/Alimentation.esch2` sans demande explicite de l'utilisateur.
- **Compatibilité multi-cible** : préserver `CONFIG_IDF_TARGET_ESP32` et `CONFIG_IDF_TARGET_ESP32S31`.
- **Dossier `webapp/`** : ne pas l'ajouter à Git tant qu'il ne contient que des fichiers vides (`0 octet`).
