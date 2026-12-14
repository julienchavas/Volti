# Volti Home Cinéma (5.1 / 7.1 + HDMI eARC) — feuille de route

Évolution **future** (non démarrée). Même appli (`webapp-v2/`), même base firmware ESP32
(BLE, NVS, OTA, sons système), mais **carte audio et moteur DSP différents** de l'enceinte stéréo.
Ce document ne fait pas partie du contrat OTA/BLE tant qu'il n'est pas figé.

## 1. Objectif

Piloter un système home cinéma **5.1 minimum, 7.1 visé** :
- entrée **HDMI eARC** (son de la TV) ;
- **délais** par canal (alignement des enceintes), **trim dB**, **crossover / bass management** (LFE, sub) ;
- **PEQ par canal** (calibration de salle) ;
- configuration et mises à jour depuis la même appli Volti.

## 2. Architecture matérielle cible

```
TV / source (eARC, LPCM 5.1/7.1)
   │ HDMI
   ▼
Module extracteur eARC → I2S/TDM8
   │ TDM8 (ou 4× I2S)
   ▼
DSP ADAU1467 (délais ≤ 1600 ms, crossovers, PEQ par canal, ASRC)
   │ TDM8 (ou 4× I2S)
   ▼
DAC 8 canaux (PCM3168A) ou 4× DAC stéréo ──► amplis / enceintes

ESP32 / ESP32-S31 : SPI/I2C → ADAU1467, BLE + appli, NVS, OTA,
                    entrée BT A2DP secondaire, CEC (volume)
```

Contraintes eARC (à garder en tête) :
- Les puces eARC brutes (Lattice SiI9437, Explore EP92H1, ITE…) sont sous **NDA / licence HDMI**
  et absentes de LCSC.
- Dolby / Atmos / DTS exigent des **licences payantes**.
- Voie DIY réaliste : source réglée en **LPCM multicanal** + **module extracteur eARC → I2S/TDM**
  du commerce (module certifié ou extracteur démonté), sans décodage propriétaire.

L'ESP32 seul est trop juste pour 8 canaux de PEQ + crossovers + délais + BT/BLE : le DSP
multicanal est déporté sur l'`ADAU1467` (SigmaStudio), l'ESP32 devient le contrôleur.

## 3. Ce que ça influence dès maintenant (sans alourdir Volti V2.1)

- **OTA (`docs/OTA.md`)** : prévoir un identifiant produit/modèle (`stereo`, `hc71`…) dans
  `CHAR_OTA` et les clés de build du manifeste, pour que la même appli retrouve le bon firmware.
- **BLE / `webapp-v2/`** : fonctions découvertes par caractéristiques optionnelles (comme `CHAR_LED`,
  `CHAR_DMX`, `CHAR_OTA`). Le HC aura sa propre caractéristique `CHAR_HC` (layout, délais ms,
  trim dB, crossover, PEQ par canal) ; `toJson()` reste inchangé (≤ 509 o). L'onglet
  Home Cinéma n'apparaît que si elle existe.
- **Calibration micro téléphone (backlog)** : prévoir un sélecteur de canal cible (stéréo
  aujourd'hui, canaux `1..8` + mesure d'impulsion pour calculer les délais plus tard).

## 4. Plan d'action

| Phase | Contenu |
| :-- | :-- |
| **0 — Prérequis** | Vérifier que la TV / source sort du **LPCM 5.1/7.1** sur eARC (pas seulement du bitstream Dolby). |
| **1 — Maintenant** | Terminer Volti Stéréo V2.1 : flash/tests LED + DMX + sons système, OTA BLE (avec identifiant modèle), gain PGA V2.1, PCB V2.1. |
| **2 — Proto sur table** | Carte d'éval `ADAU1467` + module eARC → I2S/TDM + DAC 8 canaux, pilotés par un ESP32 ; backend DSP + contrat BLE `hc` + écran canaux/délais dans `webapp-v2/`. |
| **3 — PCB** | Carte dédiée `Volti_HC` après validation à l'écoute. |

## 5. Décisions ouvertes (avant la phase 2)

- 5.1 ou 7.1 d'emblée ?
- Préampli/processeur seul, ou amplis intégrés ?
- Sorties RCA ou XLR ?
- Volume : HDMI-CEC / télécommande TV, ou seulement l'appli ?
- Entrée BT A2DP conservée sur le HC ?
