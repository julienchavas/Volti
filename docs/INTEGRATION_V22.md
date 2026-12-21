# Volti V2.2 · Intégration expérimentale du 18 décembre 2026

**Fabrication et branchement sur batterie suspendus.** Cette variante du [projet EasyEDA Pro](../hardware/Volti/Volti.eprj3) traite les quatre cartes de la [revue V2.1](REVUE_CARTES_V2_1.md). Elle exige des modules externes encore à dimensionner. Les plans et la BOM H0 décrivent uniquement la révision précédente.

## Core et commande de l’ampli

Mise à jour du 21 décembre 2026 : l’entrée `J_PWR_IN` de la Core est désormais dimensionnée pour **6–54,6 V (batterie 48 V 13S chargée)**. `U4` passe sur le buck synchrone [`LMR38020SDDAR`, `C3192337`](https://www.lcsc.com/product-detail/C3192337.html) (4,2–80 V, 85 V abs. max, 2 A, Spread Spectrum, `R_RT` = `64,9 kΩ` `C14891` pour 400 kHz, `C_VCC` supprimé car broche 6 = `PG` NC). Les protections d’entrée associées sont : `D_TVS_IN` = **`SMBJ54A`** (`C151266`, 54 V / écrêtage 87,1 V), `C_BULK` = **`RVT2A220M0607`** (`22 µF / 100 V`, `C22472095`), `F1` = **`S1206-FC-3.0A`** (`3 A / 100 V DC`, `C2691997`) et `D_LAT1` = **`BAV70,215`** (`100 V`, `C2501`). Les réglages `R_FBT = 100 kΩ`, `R_FBB = 23,2 kΩ`, `C_FF = 20 pF` et `L1 = 22 µH` restent inchangés (`5V_BUCK = 5,31 V`, `VIN_OK = 3,12 V` sur `GPIO33`). Vérifications : ERC `Schematic_Volti_Core` **0 erreur** (49 avert.), **`PCB_Volti_Core` DRC `passed` (0 violation, 0 ratline)**.

**Attention sur `J_AMP_SW` et batteries 14S** : `J_AMP_SW` (`TLP241A`) reste limité à **32 V max** (contact sec de veille, jamais relié à la puissance batterie). Pour un pack **14S (58,8 V)**, la TVS `SMBJ54A` ne convient pas (il faudrait une `SMBJ58A` et un buck 100 V type `LM5164`). Vérifier les transitoires de branchement à chaud sur banc avant mise en service définitive.

### J_AMP_SW · contact normalement ouvert

Le [Toshiba TLP241A, C2152214](https://www.lcsc.com/product-detail/C2152214.html) remplace l’étage de puissance de J_AMP_OUT. Le [bornier à vis KF301-5.0-2P, C474881](https://www.lcsc.com/product-detail/C474881.html) reste au même emplacement. **Débrancher l’ancien faisceau avant échange de carte.** Les deux bornes sont flottantes. La Core ne fournit aucune tension à l’amplificateur par ce connecteur.

| Borne | Réseau | Seule autre connexion |
|---|---|---|
| 1 | AMP_SW_A | U_AMP_SW broche 3 |
| 2 | AMP_SW_B | U_AMP_SW broche 4 |

Pour une entrée prévue pour un interrupteur, relier ses deux fils au bornier après vérification de la notice de l’ampli. L’ampli conserve sa propre alimentation protégée. Ne jamais ponter les deux pôles d’une alimentation. Le contact s’ouvre quand la Core est hors tension. Si la fermeture force la veille, le firmware actuel produit l’effet inverse de celui attendu et l’ampli risque de se réveiller à l’arrêt. Vérifier également si l’entrée attend une impulsion ou un contact maintenu.

GPIO19 actif haut pilote directement l’anode via R_AMP_LED de 270 Ω [C22966](https://www.lcsc.com/product-detail/C22966.html), soit environ 7,5 mA à 3,3 V et 1,27 V de chute LED. La cathode revient au GND numérique. R_AMP_PD de 100 kΩ rappelle la commande à zéro au reset. Sous REV3, le firmware ferme le contact après démarrage si VIN_OK est présent. La perte de VIN_OK commande son ouverture. Aucun asservissement au silence ajouté.

**Limites de conception, à valider au banc** — 32 V maximum recommandé aux bornes ouvertes selon [Toshiba, sections 8, 9 et 13](https://toshiba.semicon-storage.com/info/TLP241A_datasheet_en_20230525.pdf?did=14237&prodName=TLP241A). Réserver tout essai de petite puissance à une charge protégée, en série avec le contact, avec une cible de 1 A au maximum et déclassement thermique. Les 2 A annoncés à 25 °C diminuent de 20 mA/°C au-dessus de 25 °C. À 65 °C, la limite de courant vaut 1,2 A. À 2 A et 150 mΩ, les pertes atteindraient 600 mW pour 500 mW admissibles à 25 °C. Aucune limitation d’appel intégrée. Ne pas commuter l’alimentation d’un gros ampli.

Avant raccordement, tester à faible énergie la fermeture et l’ouverture avec une charge résistive, puis le reset, la perte de VIN et l’arrêt. Mesurer le courant LED, la tension résiduelle, la fuite et l’échauffement. Vérifier l’appel de courant réel avant utilisation sur un petit ampli. Contrôler l’empreinte CMS TP1 de la bibliothèque LCSC (rangées espacées de 9 mm, pastilles de 1,5 × 2 mm) par rapport au dessin indicatif Toshiba (8,7 mm et 1,5 × 1,6 mm).

### Détection `VIN_OK` et séparation des sorties codec (sans `J_LINE`)

Le connecteur provisoire `J_LINE` et le fil `LINE_DATA` (`IO22`) ont été supprimés le 21 décembre 2026. Aucun connecteur supplémentaire ni DAC I2S1 externe n’est nécessaire.

- **`VIN_OK` / mesure batterie `VBAT` multi-config (tout `0603`)** (`Alimentation.esch2`) : pont diviseur depuis **`VIN_PROT`** (donc `0 V` sous USB seul et tension batterie réelle dès branchement) vers `GPIO33` (`ADC1_CH5`) — `R_VIN_TOP` **`470 kΩ`** (`0603WAF4703T5E`, `C23178`), `R_VIN_BOT` **`22 kΩ`** (`0603WAF2202T5E`, `C31850`) et filtre **`C_VIN_SENSE` `100 nF`** (`CC0603KRX7R9BB104`, `C14663`) → `2,44 V` à `54,6 V` (13S). Pour optimiser la précision sur une batterie plus basse, remplacer uniquement `R_VIN_TOP` en `0603` : **`56 kΩ` (2S)**, `100 kΩ` (3S), `130 kΩ` (4S), `200 kΩ` (6S), `360 kΩ` (10S), `470 kΩ` (13S, défaut BOM). **Firmware REV=3** : basculer `GPIO33` de lecture logique + pulldown interne vers une lecture `ADC1_CH5` **sans pulldown** (et ajouter les réglages nombre de cellules `2S..13S` + valeur `R_VIN_TOP` / calibration 1 point en NVS).
- **Deux sorties analogiques ES8388 séparées** (`Codec es8388.esch2`) : `LOUT1/ROUT1` restent dédiés à `J_AUDIO_OUT` (`OUT_L`/`OUT_R` vers l’ampli) ; `LOUT2/ROUT2` passent par `C_OUT2_L`/`C_OUT2_R` (`10 µF`, `C19702`) vers `J_AUDIO_IN.5/6` (`OUT2_L`/`OUT2_R` reliés à `J_AUDIO_EXT.5/6` sur `Ext_Audio`). Le firmware `REV=3` active les deux sorties (`BOARD_ES8388_DEFAULT_OUT=0`).

Le contour de la Core reste en V2.2 (environ 90 × 54,1 mm). Revalider perçages, façade, dégagement antenne et détrompage des faisceaux existants (alimentation, LED, audio, pots).

## Audio

Le connecteur `J_ISO` est supprimé (21 décembre 2026). `J_OUT_LINE` (`DRV_OUT_L`, `AGND`, `DRV_OUT_R`) est conservé pour compatibilité. La sortie `J_XLR_OUT` est désormais pilotée par la sortie `LOUT2/ROUT2` du codec (`U2A`/`U2B`) sommée en mono par deux résistances égales :

- **Sommation mono** : `R_SUM_L` / `R_SUM_R` `1 kΩ` (`C21190`) de `DRV_L_O` / `DRV_R_O` vers `XO_SUM`. En mode filtre actif Linkwitz-Riley 4ᵉ ordre (`xover=1`), la somme aigu + grave est **plate tant que `xo_delay = 0 ms`** (−6 dB global). **Limite connue** : un délai d’alignement non nul (`xo_delay ≠ 0 ms`) crée un creux autour de `xo_freq` sur la sortie XLR chaînée.
- **Protection P48 100 V et impédance équilibrée** : `D_XO_CLAMP` (`BAV99,215`, `C2500`, clamp `AGND`/`A3V3` sur `XO_SUM`), `C_XOH` / `C_XOC` `4,7 µF / 100 V` 1206 (`C237304`), `R_XOH_BL` / `R_XOC_BL` `100 kΩ` (`C25803`), `R_XOC` `510 Ω` (`C23193`) vers `AGND` sur le point froid (`J_XLR_OUT.3`). `J_XLR_OUT.1` et `G` restent au `CHASSIS`.
- Les 4 connecteurs d’entrée/sortie verrouillés (`J_XLR_IN`, `J_JACK_IN`, `J_RCA_IN`, `J_XLR_OUT`) et `J_OUT_LINE` ont été préservés à leurs positions 3D exactes sur `PCB_Volti_Ext_Audio`. L’ensemble de la carte (sortie mono/P48, `DRV_L_O`/`DRV_R_O`, `J_RCA_IN`, `J_XLR_IN`) est rerouté : **DRC `passed` (0 violation, 0 ratline)**.

L’entrée XLR utilise les condensateurs 100 nF / 100 V et un sommateur compensé. Mesurer les paires de condensateurs et les résistances avant assemblage. Le modèle petit signal à 1 kHz prévoit environ 49, 58 et 61 dB de rejet nominal selon que zéro, une ou deux autres entrées sont occupées. Vérifier les dispersions réelles et la saturation du codec. Aucune tenue P48 démontrée sur banc. Vérifier les protections hors tension et les branchements à chaud sur banc dédié avant connexion à une console.

## DMX et Pots

DI reçoit un rappel haut de 10 kΩ, C_VISO passe à 1 µF. R_TERM 120 Ω est exclue de la BOM par défaut. Vérifier terminaison et dissipation sur câble réel. Les condensateurs et le TVS ont été déplacés. Contrôler le retour isolé sur Gerbers et au montage.

Les trois [ALPS RK0971210DBH](https://tech.alpsalpine.com/e/products/detail/RK0971210DBH/) linéaires à cran central sont à approvisionner manuellement. Confirmer entraxes, axe, empreinte et course ADC. Activer les commandes par `pots 1` puis `save`. Une configuration NVS existante reste prioritaire.

## Qualification restante

Reprendre les essais de la revue, notamment USB seul avec extensions et retour VIN, charges LED, découplage du codec, veille et thermique. Contrôler les avertissements ERC et les attributs de commande, réexporter BOM, placement, Gerbers et perçages après validation des empreintes. Aucun essai électrique ni flash effectué.
