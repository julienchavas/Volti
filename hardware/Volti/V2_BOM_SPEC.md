# Volti V2 — Architecture modulaire, Soft-Latch & BOM LCSC finale

Document de référence pour la refonte `Schematic1_1` / `PCB1_1` dans EasyEDA Pro ([Volti.eprj3](Volti.eprj3)).
Le proto V1 (`Schematic1/`) reste intact.

---

## 1. Architecture modulaire (4 cartes)

- **Connectique standardisée** : **`JST-XH 2,54 mm`** pour toutes les extensions (`Volti_Ext_*`, LED, DMX, bouton Power) et **borniers à vis `5,0 mm` (`KF301-5.0-2P`, `C474881`)** pour `J_PWR_IN` (`6–48 V`) et `J_AMP_OUT` (sortie `6–48 V` commutée vers l'ampli).

| Carte | Dimensions cibles | Rôle | Obligatoire |
| :--- | :--- | :--- | :--- |
| **`Volti_Core`** | `~50 × 58 mm` | Entrée `6–48 V` + Soft-Latch Power + Coupure Ampli + Buck `5 V` + `USB-C`/`CP2102` + `D3V3` + `A3V3` ULN + `ESP32-WROOM-32UE-N8` + `ES8388` + `74AHCT1G125` (`J_LED`) | **Oui** |
| **`Volti_Ext_Audio`** | `~55 × 35 mm` | XLR symétrique IN/OUT, RCA, Jack 3,5/6,35, AOP `TLV9062IDR` (`A3V3`), option potard `RJ1` | Non |
| **`Volti_Ext_Pots`** | `~50 × 22 mm` | 3× potards 10 kΩ (`BASS=IO34`, `MID=IO39`, `TREBLE=IO36`) + RC `100 nF`, bouton `Source` (`IO13`), option `RJ1` | Non |
| **`Volti_Ext_DMX`** | `~35 × 30 mm` | `CA-IS3098VW` (RS-485 isolé 5 kVrms + DC/DC intégré) + `120 Ω` + TVS `SM712` + XLR-3/5 femelle | Non |

---

## 2. BOM LCSC finale (déposée / vérifiée JLCPCB)

### Déjà déposés dans `Schematic1_1/ESP32.esch2`
| Réf. | Composant | Code LCSC | Boîtier | Rôle |
| :--- | :--- | :--- | :--- | :--- |
| `U2` | **`ESP32-WROOM-32UE-N8`** | `C701345` | SMD 18×25,5 | MCU BT/BLE + 8 Mo Flash (IPEX) |
| `U4` | **`LMR36520FADDAR`** *(FPWM 400 kHz)* | `C1858395` | HSOIC-8 | Buck synchrone `6–48 V → 5,0 V / 2 A` |
| `U5` | **`AMS1117-3.3`** | `C6186` *(Basic)* | SOT-223 | LDO `D3V3` (ESP32 + ES8388 DVDD/PVDD) |
| `U6` | **`TPS7A2033PDBVR`** | `C2862740` | SOT-23-5 | LDO ULN `A3V3` (6,5 µVrms, 95 dB PSRR) |
| `U7` | **`SN74AHCT1G125DBVR`** | `C7484` | SOT-23-5 | Level-shifter `3,3 → 5 V` WS2812B (`IO27`) |
| `U8` | **`TLV9062IDR`** *(carte Audio)* | `C398355` | SOIC-8 | Double AOP RRIO mono-alim `A3V3` *(choix validé ; supprimer `U9` `OPA1678IDR`)* |
| `U10` | **`CA-IS3098VW`** *(carte DMX)* | `C22472255` | SOIC-16-WB | RS-485 isolé 5 kVrms + DC/DC intégré |
| `D2` | **`SM712`** *(carte DMX)* | `C521963` | SOT-23 | Protection ESD/surtension DMX |

### À déposer pour l'alim 2 étages, le Soft-Latch & la coupure Ampli (`6–48 V`)
| Réf. | Composant | Code LCSC | Boîtier | Prix ~ | Rôle |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `Q_AMP` | **`CJU30P10A`** *(ou `TPM30P10K3`)* | — | TO-252 (DPAK) | `~$0.30` | MOSFET P `-100 V / -30 A / 48 mΩ` coupure ampli high-side |
| `Q_LAT`, `Q_DRV` | **`MMBT5551`** *(×2)* | `C2145` *(Basic)* | SOT-23 | `~$0.02` | NPN `160 V / 600 mA` (maintien latch + driver `Q_AMP`) |
| `Q_EN` | **`MMBT5401`** | `C8326` *(Basic)* | SOT-23 | `~$0.02` | PNP `150 V / 600 mA` (activation `U4.EN`) |
| `D_LAT` | **`BAV70`** *(70 V, PAS BAT54C)* | `C68978` *(Basic)* | SOT-23 | `~$0.02` | Double diode cathode commune (OU bouton / `PWR_HOLD`) |
| `DZ_EN` | **`BZT52C5V1`** | `C2117` | SOD-123 | `~$0.02` | Zener `5,1 V` protection `U4.EN` + `PWR_BTN_SENSE` |
| `DZ_GS` | **`BZT52C12`** | `C173429` | SOD-123 | `~$0.02` | Zener `12 V` protection grille `Vgs` de `Q_AMP` |
| `D_USB` | **`B5819W`** | `C8598` *(Basic)* | SOD-123 | `~$0.03` | Schottky `40 V / 1 A` OR-ing `5V_USB → 5V_SYS` |
| `L_BUCK` | **`FCH0650-220M`** *(ou `22 µH ≥ 3,5 A`)* | `C20415539` | 7,5×6,8 mm | `~$0.20` | Inductance blindée `22 µH / 4 A` pour `LMR36520` |
| `C_IN_HV` | **`GRM31CC72A475KE11L`** *(×2)* | `C237304` | 1206 | `~$0.10` | MLCC `4,7 µF / 100 V` entrée buck `6–48 V` |
| `C_BULK` | **`220 µF / 10 V`** *(faible ESR)* | — | SMD / radial | `~$0.08` | Réserve pics RF Bluetooth sur `D3V3` |
| `J_PWR_IN`, `J_AMP_OUT` | **`KF301-5.0-2P`** *(×2)* | `C474881` | Pas 5,0 mm | `~$0.10` | Borniers à vis `6–48 V` entrée & sortie ampli |
| `J_*` | **Connecteurs `JST-XH 2,54 mm`** | — | 2P, 3P, 4P, 6P | — | `J_PWR_BTN`(2P), `J_LED`(3P), `J_AUDIO_OUT`(3P), `J_DMX`(4P), `J_AUDIO_IN`(6P), `J_CTRL`(6P) |

---

## 3. Bouton Power Soft-Latch & Coupure Ampli (`6–48 V`)

```text
J_PWR_IN (6..48V) ──► F1 7A ──► Q_RP (P-MOS idéal, CJU30P10A) ──► VIN_PROT (TVS SMBJ51A + 22µF/63V) ──┬──► [Q_AMP P-MOSFET -100V] ──► J_AMP_OUT (Ampli)
                                                  │           ▲ (C_GS 100nF soft-start + Zener 12V)
                                                  │       Q_DRV (MMBT5551) ◄── IO19 (AMP_EN, pull-down 100kΩ)
                                                  │
                                                  └──► Q_EN (MMBT5401) ──► U4.EN (LMR36520 5V)
                                                           ▲
                                         BAV70 (D_LAT) ────┴────◄── IO4 (PWR_HOLD)
                                               ▲
                                    Bouton Power (vers GND) ──► IO21 (PWR_BTN_SENSE, pull-up 10kΩ D3V3)
```

- **Appui court (carte éteinte, ~0 µA en veille)** : le bouton tire la base de `Q_EN` à la masse via `D_LAT` → `U4.EN` monte (`C_EN = 4,7 µF` maintient ~`680 ms`) → l'ESP32 boote, passe `IO4 (PWR_HOLD) = 1` puis active `IO19 (AMP_EN) = 1` **après** l'init `ES8388` (anti-ploc matériel).
- **Appui long (~2 s, carte allumée)** : l'ESP32 lit `IO21 (PWR_BTN_SENSE) == 0`, sauvegarde la NVS si besoin, coupe `IO19 (AMP_EN) = 0` (coupe l'ampli avant le DSP → zéro ploc), puis met `IO4 (PWR_HOLD) = 0` → extinction totale dès que le bouton est relâché.
- **Valeurs critiques (vérifiées de `6 V` à `48 V`)** :
  - Soft-latch : `R_BE(Q_EN) = 100 kΩ`, `R_B(Q_EN) = 100 kΩ`, `R_EN = 33 kΩ` (`< 60 mW` @ 48 V, `4,43 V` @ 6 V), `R_PD(U4.EN) = 100 kΩ`, `C_EN = 4,7 µF / 16 V`, `R_BASE(Q_LAT) = 10 kΩ`.
  - Driver ampli `Q_AMP` : `R_GS = 100 kΩ`, `C_GS = 100 nF / 25 V` (rampe ~`5 ms`), `DZ_GS = BZT52C12`, `R_G = 22 kΩ` (0603/0805, `59 mW` @ 48 V, `4,84 V |Vgs|` @ 6 V), `R_BASE(Q_DRV) = 10 kΩ`, `R_PD(AMP_EN) = 100 kΩ` (ampli strictement coupé au reset/boot).

---

## 4. Plan de brochage `Volti_Core` V2 (`ESP32-WROOM-32UE-N8`)

| GPIO | Fonction V2 | Notes |
| :--- | :--- | :--- |
| `IO0` | `I2S_MCLK` | **Résistance série `47 Ω`** vers `ES8388.MCLK` |
| `IO5 / 25 / 26 / 35` | `I2S BCK / WS / DOUT / DIN` | Identique V1 (`IO35` input-only) |
| `IO18 / 23` | `I2C SDA / SCL` | Identique V1 (`ES8388` `0x10`) |
| `IO34 / 39 / 36` | Potards `BASS / MID / TREBLE` | **100 % ADC1** (`BASS` libère `IO13`) |
| `IO13` | `BTN_SRC` (optionnel) | Bouton Source sur `J_CTRL` |
| `IO27` | `LED_DATA` (WS2812B) | Via `SN74AHCT1G125` + `330 Ω` → `J_LED` |
| `IO32` | `DMX_TX` (`UART2`) | Vers `J_DMX` (`CA-IS3098VW`) |
| **`IO4`** | **`PWR_HOLD`** | Maintien alim `U4` (1 = ON, 0 = OFF) |
| **`IO21`** | **`PWR_BTN_SENSE`** | Lecture bouton Power (pull-up `10 kΩ` `D3V3` + diode `D_LAT`) |
| **`IO19`** | **`AMP_EN`** | Commande `Q_AMP` (`100 kΩ` pull-down, anti-ploc & veille auto) |

### Connecteurs d'extension (`Volti_Core`)
- **`J_PWR_IN`** (`KF301-5.0-2P`) : `1: VIN (6..48V)`, `2: GND`
- **`J_AMP_OUT`** (`KF301-5.0-2P`) : `1: AMP_VIN (6..48V commuté)`, `2: GND`
- **`J_PWR_BTN`** (`JST-XH 2P`) : `1: PWR_BTN`, `2: GND` *(bouton Power châssis)*
- **`J_LED`** (`JST-XH 3P`) : `1: 5V_SYS`, `2: LED_DATA_5V`, `3: GND`
- **`J_AUDIO_OUT`** (`JST-XH 3P`) : `1: OUT_L`, `2: AGND`, `3: OUT_R`
- **`J_DMX`** (`JST-XH 4P`) : `1: 5V_SYS`, `2: D3V3`, `3: IO32 (DMX_TX)`, `4: GND`
- **`J_AUDIO_IN`** (`JST-XH 6P`, ↔ `J_AUDIO_EXT` carte Audio) : `1: A3V3`, `2: AGND`, `3: IN_L`, `4: IN_R`, `5: OUT_L`, `6: OUT_R`
- **`J_CTRL`** (`JST-XH 6P`) : `1: D3V3`, `2: POT_BASS`, `3: POT_MID`, `4: POT_TREBLE`, `5: BTN_SRC`, `6: GND`

## 6. Révision V2.1 (revue hardware, 11/12/2026)
- **Entrée Core** : `D1 SS510` supprimée → `F1` Bel C1Q 7 A (`C3157324`) + `Q_RP` `CJU30P10A` (`C7435394`, P-MOS idéal anti-inversion) + `DZ_RP` `BZT52C12` + `R_RP 100k` + TVS `SMBJ51A` (`C163658`) + `C_BULK 22µF/63V` (`C72501`) + `C_IN_HF 100nF/100V` (page `Protection_V2_1`).
- **Soft-latch** : pull-downs déplacés sur les bases (`R_HOLD_PD` → `HOLD_BASE`, `R_AMP_PD` → `AMP_BASE`) ; `R_G 22k`, `R_EN 47k`, `C_EN 10µF/25V`.
- **3V3** : `U5` → `AP2114H-3.3` (`C150716`, 1 A) ; `D_OR1` → `SS34`. USB : ESD `USBLC6-2SC6` (`C7519`), `CP_VDD` séparé (+1µF/100nF). Sorties `OUT_L/R` : bleed `47k` vers `AGND`.
- **DMX** : `SEL` → `VISO` (VISO 5 V), `C_DMX_VIO 1µF`, XLR `NC3FAH1` (`C368476`) : `1 GND_ISO`, `2 D-`, `3 D+`.
- **Audio** : refonte complète en récepteurs différentiels `TLV9062` mono `A3V3` (XLR atténué ×0,21, RCA/Jack ×0,47 → prévoir gain PGA `ES8388`), sorties tamponnées, XLR OUT à impédance équilibrée, châssis → `AGND` via `0Ω // 10nF`. Connecteurs façade corrigés (`2026-12-14`, PCB `100,6 × 45,0 mm`) : `J_XLR_IN` = `NCJ6FA-H` (`C368458`, femelle), `J_JACK_IN` = `PJ-307N4` (`C2884992`, Jack 3,5 mm stéréo TRS, `1=AGND, 2=L, 3=R, 4=NC`), `J_RCA_IN` = `XDJK-0271-1650` (`C7527522`, double RCA, `1=L, 2=AGND, 3=R`), `J_XLR_OUT` = `DIN-327` (`C309324`, XLR 3 broches mâle coudé, `1/G=CHASSIS, 2=DRV_OUT_L, 3=XO_COLD`).
- **PCB Core** : placement + routage complet, DRC 0, îlot `AGND` (L1+L2) côté codec, coutures GND/AGND. Cartes `Ext_*` routées (DRC 0) : Audio `100,6 × 50,8 mm`, DMX `44,5 × 34,3 mm` (plans `GND`/`GND_ISO` séparés), Pots `48,3 × 22,9 mm`.

---

## 5. Répartition par carte dans EasyEDA Pro (`Volti.eprj3`)
Créer 3 nouveaux schémas + PCB dans `Volti.eprj3` en plus de `Schematic1_1 / PCB1_1` (`Volti_Core`) :

1. **`Volti_Core` (`Schematic1_1`)** :
   - Garder : `U2` (`ESP32-WROOM-32UE-N8`), `U4` (`LMR36520`), `U5` (`AMS1117-3.3`), `U6` (`TPS7A2033`), `U7` (`74AHCT1G125`), `U35` (`ES8388`), `U45` (`CP2102`), `USB2`, `D1` (`SS510`), `Q1/Q5`, `SW4/SW5`.
   - Déposer : `Q_AMP` (`CJU30P10A` / `TPM30P10K3`), `MMBT5551` (`C2145` ×2), `MMBT5401` (`C8326`), `BAV70` (`C68978`), `BZT52C5V1` (`C2117`), `BZT52C12` (`C173429`), `B5819W` (`C8598`), `FCH0650-220M` (`C20415539`), `GRM31CC72A475KE11L` (`C237304` ×2), `220 µF / 10 V`, `KF301-5.0-2P` (`C474881` ×2), connecteurs `JST-XH` (`2P`, `3P` ×2, `4P`, `6P` ×2).
   - Supprimer de `Schematic1_1` : `U1` (`WROVER`), `U3` (`TPSM365`), `U46` (`A0315S`), `U9` (`OPA1678`), et déplacer les parties Audio/Pots/DMX vers les 3 cartes ci-dessous.
2. **`Volti_Ext_Audio`** :
   - Déposer : `U8` (`TLV9062IDR`, `C398355` ×2 si IN+OUT), embases XLR / RCA / Jack 3,5 ou 6,35, `JST-XH 6P` (`J_AUDIO_IN`), `JST-XH 3P` (`J_AUDIO_OUT`), option `RJ1`.
3. **`Volti_Ext_Pots`** :
   - Déposer : 3× potentiomètres 10 kΩ linéaire (`BASS`, `MID`, `TREBLE`), bouton `Source`, `JST-XH 6P` (`J_CTRL`), option `RJ1`.
4. **`Volti_Ext_DMX`** :
   - Déposer : `U10` (`CA-IS3098VW`, `C22472255`), `D2` (`SM712`, `C521963`), embase XLR-3 (ou XLR-5) femelle, `JST-XH 4P` (`J_DMX`).
