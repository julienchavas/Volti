# Volti V2 — Architecture modulaire & BOM LCSC vérifiée

Document de référence pour la refonte `Schematic1_1` / `PCB1_1` dans EasyEDA Pro ([Volti.eprj3](Volti.eprj3)).
Le proto V1 (`Schematic1/`) reste intact.

---

## 1. Architecture modulaire (4 cartes)

| Carte | Dimensions cibles | Rôle | Obligatoire |
| :--- | :--- | :--- | :--- |
| **`Volti_Core`** | `~45 × 55 mm` | Alim 2 étages (`6–48 V` + `USB-C 5 V`), `ESP32-WROOM-32UE-N8`, `CP2102`, `ES8388`, `74AHCT1G125` (`J_LED`), connecteurs extensions | **Oui** (autonome en BT + sortie ligne + LED) |
| **`Volti_Ext_Audio`** | `~55 × 35 mm` | XLR symétrique IN/OUT, RCA, Jack 3,5/6,35, AOP mono-alim `TLV9062IDR` sur `A3V3`, option potard volume `RJ1` | Non |
| **`Volti_Ext_Pots`** | `~50 × 22 mm` | 3× potentiomètres 10 kΩ (`BASS=IO34`, `MID=IO39`, `TREBLE=IO36`) + RC `100 nF`, bouton `Source` (`IO13`), option `RJ1` | Non |
| **`Volti_Ext_DMX`** | `~35 × 30 mm` | Transceiver RS-485 isolé `CA-IS3082WX` + `B0505S-1WR3` + `120 Ω` + TVS `SM712` + embase XLR-3/5 femelle | Non |

---

## 2. BOM LCSC vérifiée (coût maîtrisé & gros stock)

| Réf. Schéma | Composant | Code LCSC | Boîtier | Prix unit. ~ | Stock LCSC | Rôle |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `U1` | **`ESP32-WROOM-32UE-N8`** *(ou `32E-N8`)* | **`C701345`** *(ou `C701342`)* | SMD 18×25,5 | `~$3.20` | ~2k *(~24k)* | MCU BT/BLE + 8 Mo Flash (IPEX conseillé en caisson) |
| `U3` | **`LMR36520FADDAR`** *(FPWM 400 kHz)* | **`C2879423`** | HSOIC-8 | `~$0.65` | ~3.5k+ | Buck synchrone `6–48 V → 5,0 V / 2 A` (sans PFM audible) |
| *Alt `U3`* | *`TPS54260DGQR` (+ diode `SS36`)* | *`C129994`* | MSOP-10 | `~$0.60` | ~26k | Alternative si besoin de stock encore plus massif |
| `U_D3V3` | **`AMS1117-3.3`** | **`C6186`** | SOT-223 | `~$0.04` | Millions | LDO numérique `D3V3` (1 A, ESP32 + ES8388 DVDD/PVDD) |
| `U_A3V3` | **`TPS7A2033PDBVR`** | **`C2862740`** | SOT-23-5 | `~$0.21` | ~146k | LDO analogique **ULN** (`6,5 µVrms`, **95 dB PSRR**) → `A3V3` |
| `U_LED` | **`SN74AHCT1G125DBVR`** | **`C7484`** | SOT-23-5 | `~$0.10` | ~10k | Level-shifter `3,3 V → 5 V` pour WS2812B (`IO27`) |
| `U41/U42` | **`TLV9062IDR`** *(carte Audio)* | **`C398355`** | SOIC-8 | `~$0.12` | ~176k | Double AOP RRIO faible bruit mono-alim `3,3 V` (remplace TL072 + ±15 V) |
| *Alt Hi-Fi* | *`OPA1678IDR` (sur `5 V`)* | *`C192421`* | SOIC-8 | `~$0.80` | En stock | Alternative ultra-faible distorsion (nécessite alim `>= 4,5 V`) |
| `U_DMX` | **`CA-IS3082WX`** *(carte DMX)* | **`C5287661`** | SOIC-16 | `~$1.31` | ~5.3k | Transceiver RS-485 isolé 5 kVrms (supprime boucles de masse) |
| `U_ISO` | **`B0505S-1WR3`** *(carte DMX)* | *(multi-marques)* | SIP-4 | `~$0.40` | Gros stock | DC/DC isolé `5 V → 5 V_ISO` pour le bus DMX |
| *Alt 1 puce* | *`CA-IS3098VW`* | *`C22472255`* | SOIC-16-WB | — | En stock | RS-485 isolé + DC/DC intégré en un seul boîtier |
| `D_TVS` | **`SM712`** *(carte DMX)* | *(MDD/TechPub)* | SOT-23 | `~$0.04` | Gros stock | Protection ESD/surtension bidirectionnelle RS-485 |

*(Composants conservés de la V1 : `ES8388`, `CP2102-GMR`, `Q1/Q5 SS8050`, `TYPEC-304-ACP16`, ferrites `BLM18SG121TN1D`.)*

---

## 3. Schéma d'alimentation 2 étages & règles critiques

```text
POWER_IN (6..48 V) ──► D_IN (SS510) ──► LMR36520FADDAR (5,0 V FPWM) ──┐
                                                                       ├──► 5V_SYS ──► U_LED (74AHCT1G125) + J_DMX
USB-C (5 V, CC1/CC2 5,1kΩ) ──► D_USB (SS34 / B5819W) ──────────────────┘     │
                                                                             ├──► AMS1117-3.3 (D3V3 + 220 µF) ──► ESP32 + ES8388 DVDD/PVDD
                                                                             └──► TPS7A2033 (A3V3) ──► ES8388 AVDD/HPVDD + TLV9062
```

### Passifs exacts pour `LMR36520FADDAR` (`5,0 V` / `2 A`, `fsw = 400 kHz`)
- **Pont diviseur `FB`** (`VFB = 1,0 V`) : `R_top = 100 kΩ 1%`, `R_bot = 24,9 kΩ 1%` → `Vout = 5,016 V`.
- **Inductance `L_BUCK`** : **`22 µH`** blindée, `Isat >= 3,5 A`, DCR < 80 mΩ.
- **Capacités entrée (`6–48 V`)** : `2× 4,7 µF / 100 V` X7R + `100 nF / 100 V` au plus près de `VIN`/`GND` (+ option bulk `47 µF / 63 V` électrolytique).
- **Capacités sortie (`5,0 V`)** : `2× 22 µF / 16 V` X7R, `C_BOOT = 100 nF / 16 V`, `C_VCC = 1 µF / 16 V`.

### Corrections V1 à conserver / appliquer sur `Volti_Core`
1. **`IO0` (`MCLK`)** : résistance série **`47 Ω`** vers `ES8388.MCLK` (évite de bloquer le mode boot/flash).
2. **USB-C (`USB2`)** : `CC1` et `CC2` chacun à `GND` via **`5,1 kΩ`** (support câbles USB-C ↔ USB-C).
3. **Reset `EN`** : `10 kΩ` pull-up + **`1 µF`** vers `GND` + `Q1/Q5` (`C283/C284 100 nF`).
4. **Rail `D3V3`** : condensateur bulk **`220 µF / 6,3–10 V` faible ESR** près du module ESP32 (supprime les brownouts RF).
5. **Codec `ES8388`** : `DGND` relié à `GND` ; `CE` tiré à `DGND` via `10 kΩ` (`0x10`) ; ferrites `BLM18` + `10 µF` + `100 nF` sur `AVDD`/`HPVDD` (`A3V3`) et `DVDD`/`PVDD` (`D3V3`) ; masses `AGND` et `DGND` reliées en **un seul point étoile** sous l'`ES8388`.
6. **Suppression `A0315S-2WR3` (`U46`)** : plus de ±15 V ; les AOP `TLV9062IDR` fonctionnent en mono-alim `A3V3` polarisés à `VMID` (`1,65 V`, pont `2× 10 kΩ` + `10 µF`).

---

## 4. Connecteurs d'extension (`Volti_Core`, `JST-XH 2,54 mm` ou `JST-PH 2,0 mm`)

| Connecteur | Broches | Signaux |
| :--- | :--- | :--- |
| **`J_PWR`** | 2P | `1: POWER_IN (6..48V)`, `2: GND` |
| **`J_AUDIO_OUT`** | 3P | `1: OUT_L`, `2: AGND`, `3: OUT_R` (vers ampli ou `Volti_Ext_Audio`) |
| **`J_AUDIO_IN`** | 6P | `1: IN_L1`, `2: IN_R1`, `3: AGND`, `4: IN_L2`, `5: IN_R2`, `6: A3V3` |
| **`J_CTRL`** | 6P | `1: D3V3`, `2: GND`, `3: IO34 (BASS)`, `4: IO39 (MID)`, `5: IO36 (TREBLE)`, `6: IO13 (BTN_SRC)` |
| **`J_LED`** | 3P | `1: 5V_SYS`, `2: LED_DATA_5V (via 74AHCT1G125 + 330 Ω)`, `3: GND` |
| **`J_DMX`** | 4P | `1: 5V_SYS`, `2: GND`, `3: IO32 (DMX_TX / UART2)`, `4: NC / DE` |

---

## 5. Prochaine étape EasyEDA Pro
1. Dans `Schematic1_1`, placer les nouveaux composants LCSC (`C701345`/`C701342`, `C2879423`, `C6186`, `C2862740`, `C7484`, `C398355`, `C5287661`) depuis la bibliothèque LCSC et sauvegarder.
2. Antigravity met à jour le câblage des feuilles `.esch2` de `Schematic1_1` + ajoute `BOARD_REV_V2` (`BASS = IO34`, `BTN_SRC = IO13`) dans `main/board_config.h`.
