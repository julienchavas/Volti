# Volti · Revue des quatre cartes V2.1

18 décembre 2026 · [Projet EasyEDA](../hardware/Volti/Volti.eprj3) · [Nomenclature](h0/BOM.csv) · [Brochages](h0/Interfaces.csv) · [Suivi V2.2](SUIVI.md)

**Avis de fabrication défavorable en l’état.** Les quatre PCB sont routés et cohérents avec leurs schémas. La Core reste à reprendre pour les batteries visées et l’Audio pour la sécurité des liaisons XLR. Conserver la coupure physique de la puissance ampli commandée par la Core. Les modes réduit à 6 V et pleine charge dès 7 V sont des objectifs de la prochaine révision.

| Priorité | Risque | À faire avant validation |
|---|---|---|
| Bloquant · Core | Pack chargé, transitoires, ampli au potentiel du pack | Ne pas brancher de pack 48 V sur cette révision. Qualifier protection, coupure, précharge et plage réelle de l’ampli. |
| Bloquant · Audio | La P48 externe sur XLR OUT peut dépasser la tenue des condensateurs et parvenir à l’ampli | Ne pas raccorder cette sortie à une entrée avec alimentation fantôme. Séparer et protéger le départ XLR. |
| Majeur · Core | Les extensions peuvent tirer du courant du PC. L’ampli peut démarrer au retour de VIN | Sélection de source, limitation des branches et verrouillage matériel de l’ampli. |
| Majeur · Audio | Réjection de mode commun variable, saturation et mélange involontaire | Séparer récepteur différentiel et sommateur. Fixer les niveaux et la fonction de XLR OUT. |
| Majeur · DMX | Découplage éloigné, protection au bout des pistes, états transitoires et terminaison | Replacer les composants, définir le repos et vérifier les Gerbers des deux faces. |
| Majeur · Pots | La loi des réglages ne correspond pas au zéro logiciel. Entrées ouvertes sans extension | Choisir une loi linéaire ou calibrer. Détecter ou désactiver la carte absente. |

## Périmètre et preuves

Aucun `Volti.eprj2` retrouvé sur le poste lors du relevé. L’éditeur utilise le projet dossier `hardware/Volti/Volti.eprj3`. Revue de son état **enregistré**, hors `Volti_Proto`, `Schematic1` et `PCB1`. Base Git `0c7be45`. Depuis `7a041e9`, les écarts locaux du périmètre portent sur les métadonnées et l’unité d’affichage de la Core. Empreintes SHA-256 du manifeste, des 7 feuilles, des 4 configurations de schéma et des 4 PCB identiques au relevé H0 local du 15 décembre.

Contrôles via le serveur MCP intégré à EasyEDA Pro 4.1.128, sur copie isolée. ERC strict par schéma complet, netlists Protel2 comparées aux groupes de broches des enregistrements `PAD_NET` des PCB d’origine, indépendamment des noms de nets. Reconstruction des plans sur copie, DRC détaillé et lecture des connexions restantes. Session de contrôle fermée, fenêtre utilisateur laissée ouverte.

| Carte | Contour mm | Repères | Nets connectés | Broches comparées | Écarts | Alertes ERC | DRC / liaisons restantes | Vias |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Core | 90 × 45 | 100 | 70 | 298 | 0 | 40 | 0 / 0 | 235 |
| Audio | 100,58 × 44,96 | 57 | 36 | 141 | 0 | 22 | 0 / 0 | 45 |
| DMX | 44,45 × 34,29 | 10 | 8 | 36 | 0 | 8 | 0 / 0 | 15 |
| Pots | 48,26 × 22,86 | 9 | 6 | 34 | 0 | 9 | 0 / 0 | 5 |
| **Ensemble** | | **176** | **120** | **509** | **0** | **79** | **0 / 0** | **300** |

- **ERC** — Aucune erreur. 73 groupes hors grille, 4 groupes de broches flottantes et 2 groupes d’attributs fournisseur. Examiner les broches une par une avant marquage NC, dont USB A8/B8, sorties inutilisées du codec, J_JACK_IN.4 et U1.3/11 du DMX. Un groupe peut comprendre plusieurs broches.
- **Format des sources** — 10 des 11 fichiers échouent à la validation stricte. Les 549 champs obligatoires absents concernent `fontWeight`, la grille, l’affichage et les préférences. La feuille Protection_V2_1 est dépourvue de CANVAS explicite. Ces diagnostics sont distincts des contrôles électriques. Sur DMX, deux `POURED` sans parent, lignes 1107 et 1109 du [PCB](../hardware/Volti/pcb/PCB_Volti_Ext_DMX.epcb2), subsistent sur la copie après reconstruction. Nettoyer sur copie, réouvrir, comparer cuivre exporté et perçages avant/après, reprendre format et DRC.
- **Achats** — 63 codes LCSC distincts. Les 176 couples repère/code fournisseur concordent avec les netlists, les repères PCB et les 82 contacts documentés concordent aussi. Cela ne valide pas les modèles de bibliothèque. Rapprocher les attributs de [Q_RST et Q_BOOT](https://www.lcsc.com/product-detail/C2150.html), [D_LAT1](https://www.lcsc.com/product-detail/C68978.html), [DZ_EN](https://www.lcsc.com/de/product-detail/C2117.html), [DZ_GS](https://www.lcsc.com/product-detail/C173429.html), [R_CC1/2](https://www.lcsc.com/product-detail/_UNI-ROYAL-Uniroyal-Elec-_C23186.html) et R_TERM. Vérifier sur plans constructeur brochages, orientations et empreintes avant commande.
- **Limites** — Les dimensions viennent du contour, hors prises et axes. Distances entre centres de pastilles à vol d’oiseau. Longueurs de pistes obtenues en sommant les segments rectilignes de chaque net, branches comprises, hors vias et surfaces. Le DRC applique les règles enregistrées, avec un espacement par défaut entre composants de zéro sur Core selon [H0](H0_H1.md). Ni isolation certifiée, ni impédances, ni thermique, ni dossier fabricant, ni fonctionnement réel validés.

## 1 · Core

### Entrée, alimentation et puissance ampli

Chemin relevé sur [Protection](../hardware/Volti/sch/Schematic_Volti_Core/Protection_V2_1.esch2) et [Alimentation](../hardware/Volti/sch/Schematic_Volti_Core/Alimentation.esch2). J_PWR_IN → F1 7 A → Q_RP → VIN_PROT. Ce rail dessert U4 et Q_AMP → J_AMP_OUT. La sortie ampli suit VIN aux chutes près. Elle ne régule pas la tension.

| Point contrôlé | Résultat et conséquence |
|---|---|
| Haute tension | [SMBJ51A C163658](https://www.lcsc.com/pt/product-detail/TVS_Polytronics-Tech-SMBJ51A_C163658.html) donnée pour 51 V permanents. Un bloc 48 V +10 % atteint 52,8 V. Des packs 13S et 14S à 4,2 V par cellule atteignent 54,6 et 58,8 V. Dépasser 51 V sort de la spécification sans prédire le début de conduction. |
| Transitoires | L’écrêtage spécifié à 82,4 V au courant d’essai dépasse les 63 V de C_BULK et les 70 V absolus du [LMR36520](https://www.ti.com/lit/ds/symlink/lmr36520.pdf), limité à 65 V en service. La pointe réelle dépend de la source et du câble. Changer uniquement la TVS laisse les autres marges ouvertes. |
| Protection | Vérifier le pouvoir de coupure du [fusible](https://www.belfuse.com/products/circuit-protection/fuses/c1q-7) face au courant du pack. Une inversion à chaud entre +60 et −60 V peut imposer 120 V avec condensateur chargé. Vérifier aussi les retours par masses USB, câble audio et châssis. |
| Courant et pertes | Avec deux [CJU30P10A](https://atta.szlcsc.com/upload/public/pdf/source/20230625/EF0AF26EF903849E249B3E69D26C989B.pdf) de 55 mΩ chacun à −10 V de grille et 25 °C, pertes de 0,44 / 2,75 / 5,39 W à 2 / 5 / 7 A, hors courant du buck dans Q_RP. Le calibre 7 A ne garantit pas 7 A continus vers l’ampli. |
| Appel de courant | Le réseau de grille (22 kΩ en parallèle avec 100 kΩ, 100 nF) donne environ 1,8 ms. La montée réelle dépend du MOS et de la charge. À 60 V et 1 000 µF, une montée de 2 ms demanderait 30 A moyens. Énergie stockée 1,8 J. À 2 A limités, compter au moins 30 ms sans consommation. |
| Veille et démarrage | À 48 V avec DZ_RP vers 12 V, R_RP seule absorbe environ 360 µA. R_EN 47 kΩ, R_PD 100 kΩ et C_EN 10 µF donnent 320 ms en charge. À 6 V, le modèle H0 prévoit 1,06 V sur EN après 100 ms pour un seuil haut de calcul de 1,30 V. Le démarrage par appui bref reste incertain. |

**Révision à mener.** Conserver la coupure réelle par la Core. Séparer les protections logique et ampli, imposer l’arrêt au reset et sur perte de VIN, prévoir blocage inverse, limitation d’appel et détection de défaut. Définir les limites depuis la source, le BMS, le câble et l’ampli réels. Relever tension admissible, courant moyen/crête, capacité d’entrée, MUTE et délai de décharge. Vérifier l’aire de fonctionnement sûre à chaud. La cible 6–60 V appartient à [l’étude H1](H1_ALIMENTATION.md). Le calcul [h1_power.py](../tools/h1_power.py) relancé donne à 7 V / 1,6 A une marge de +80 mV avec 0,8 V de chute et −115 mV avec 1 V. Cette variante reste à qualifier.

### Distribution, USB et séquencement

- U4 vise environ **5,31 V** avant D_OR1, avec référence 1 V et pont 100 kΩ / 23,2 kΩ. D_OR1 et D_OR2 réunissent le buck et l’USB sur 5V_SYS. Les deux sorties J_LED.1 et J_DMX.1 sont directement sur ce rail. L’USB peut donc alimenter les extensions. Les deux résistances CC de 5,1 kΩ n’imposent aucune limite de courant aux charges.
- U5 AP2114H dissiperait 0,85 W pour 5 V → 3,3 V à 0,5 A. U6 TPS7A20 alimente l’analogique et la carte Audio. Vérifier chutes, ondulation et températures en émission radio. Pour 24 LED à 60 mA chacune, hypothèse haute, prévoir 1,44 A. Avec 0,70 A de logique/audio et 0,30 A DMX, le total atteint 2,44 A contre 2 A pour U4. Les réglages 24 LED à 30 % ne limitent pas matériellement le courant.
- Réserver l’USB au service, commuter séparément LED et DMX depuis la source principale, limiter chaque départ et inhiber les données hors alimentation. [U7](https://www.ti.com/lit/ds/symlink/sn74ahct1g125.pdf) requiert 4,5 à 5,5 V et son OE actif bas est à la masse. Sur grand ruban externe, omettre le +5 V Core du câble et séparer le retour de puissance.
- Le [contrôleur](../main/control/power_controller.cpp) active IO4 tôt, puis IO19 après 300 ms sans preuve de présence de VIN ni de fin de précharge. Il attend le relâchement, détecte l’appui de 2 s, coupe IO19 puis IO4 après 250 ms. Si le PC maintient le processeur alimenté, la tâche peut se terminer avec `shutting_down_` verrouillé. Prévoir réarmement volontaire et inhibition matérielle même en présence d’une commande logicielle. Le bouton déporté rejoint la commande haute tension via D_LAT1. Revoir son potentiel au repos et l’isoler de cette branche.

### Module, codec et routage

Le [WROOM-32UE-N8](https://documentation.espressif.com/esp32-wroom-32e_esp32-wroom-32ue_datasheet_en.pdf#page=3) embarque 8 Mo de flash, sans PSRAM, et nécessite une antenne externe. Prévoir antenne, coaxial et dégagement mécanique. Les [défauts IDF](../sdkconfig.defaults) sélectionnent 4 Mo et désactivent le codec externe. Vérifier partitions et mémoire disponible avec audio et BLE simultanés avant d’envisager AAC. Le [profil carte](../main/board_config.h) doit être compilé avec **BOARD_VOLTI_REV=2**. La valeur de repli 1 désactive le maintien et change l’affectation des commandes.

| Fonction | GPIO ESP32 vérifiés | Observation |
|---|---|---|
| MCLK, BCK, WS, données vers / depuis codec | 0, 5, 25, 26, 35 | MCLK partagé avec BOOT, R_MCLK 100 Ω à 2,50 mm de la pastille IO0. Contrôler démarrage et horloge en charge. |
| SDA, SCL | 18, 23 | Rappels 10 kΩ, CE bas via R_CE, adresse prévue 0x10. Vérifier les fronts à 100 kHz. |
| Maintien, bouton, ampli | 4, 21, 19 | Rappel du bouton par le logiciel. Ajouter la validation de source. |
| EQ et source | 34, 39, 36, 13 | Toutes les voies EQ sur ADC1. |
| LED, DMX | 27, 32 | R_LED 470 Ω. Aucune commande DE dédiée. |

U35 utilise LIN1/RIN1 et LOUT1/ROUT1, cohérents avec les défauts du [pilote](../main/audio/es8388_driver.cpp). Éviter la sélection de LIN2 ou OUT2 seule sur ce montage. J_AUDIO_OUT reçoit directement les sorties découplées du codec, indépendamment des suiveurs de l’extension. Valider leur charge si les deux départs sont utilisés.

- C_IN_HF est à 1,80 mm de U4.2, C_ESP2 à 2,15 mm de U1.2. Vérifier aussi les chemins de retour. VIN_RAW et AMP_VOUT utilisent respectivement 1,8 et 2,2 mm de piste. VIN_PROT comporte également une surface de cuivre. Mesurer l’échauffement aux étranglements et borniers avec épaisseur réelle.
- Les limites dessinées GND/AGND sont à x ≈ 71,0 mm sur les deux couches. MCLK franchit cette limite vers y = −20,0 mm et les quatre autres nets I²S vers −24,1 à −25,6 mm. Le pont R_GND_TIE est à −26,7 mm. Vérifier la continuité du retour sous les horloges, particulièrement MCLK, et rapprocher le passage du pont ou revoir le plan. Le tracé d’un polygone ne décrit pas à lui seul le courant de retour.
- USB D+ totalise 22,74 mm et deux vias, D− 19,42 mm sans via. Les branches réversibles sont comprises. Revoir le couplage, le passage par U_ESD, les changements de couche et la référence de masse. Tester les deux sens de fiche, l’énumération, RTS/DTR et le flash.

## 2 · Extension Audio

[Schéma](../hardware/Volti/sch/Schematic_Volti_Ext_Audio/P1.esch2) · [PCB](../hardware/Volti/pcb/PCB_Volti_Ext_Audio.epcb2)

**Sortie XLR et alimentation fantôme.** U2 est monté en suiveur stéréo. La broche 2 de J_XLR_OUT est reliée directement à DRV_OUT_L, également présent sur J_OUT_LINE.1. La broche 3 rejoint AGND par R_XOC 100 Ω et C_XOC 10 µF. C’est une tentative d’équilibrage d’impédances avec une seule branche pilotée. La charge de l’ampli modifie cet équilibre. R_CHAS 0 Ω relie CHASSIS et AGND, en parallèle de C_CHAS.

Une entrée de console peut appliquer une [P48 externe](https://www.ti.com/lit/an/sboa320a/sboa320a.pdf) aux deux contacts. À 48 V via 6,81 kΩ par conducteur, sans ampli et en régime continu idéal, R_OL_BL 47 kΩ donne **41,9 V sur J_OUT_LINE.1**. Avec le suiveur à 1,65 V, C_OL2 voit environ 40,3 V et C_XOC environ 48 V. Tous deux sont des [10 µF / 10 V](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/43/CL10A106KP8NNNC_Spec.pdf). Le modèle suppose des composants intacts. La tension réelle en défaut ou ampli connecté dépend des charges et protections.

Séparer le départ XLR du départ ampli **avant** les composants de liaison. Dimensionner le blocage continu des deux conducteurs pour la tension maximale et les transitoires, envisager ≥63 V avec marge à vérifier, limiter les courants de branchement et de décharge, protéger les AOP alimentés et éteints. À l’entrée combo, C_XH et C_XC sont des [1 µF / 50 V](https://static.datasheets.com/doc/12401360-samsung-cl10a105kb8nnnc-ds.pdf). En cas de [P48 accidentelle à 52 V](https://ips.org.uk/encyclopedia/phantom-power/), ils pourraient voir 50,35 V carte active et 52 V carte éteinte. La carte ne fournit pas de P48.

**Fonction de sortie.** Avec le [filtre actif](../main/dsp/dynamic_bass_dsp.h) engagé, L contient les aigus et R les graves, même en bypass. La XLR transporte donc uniquement les aigus. Si elle doit chaîner une autre enceinte en large bande, prévoir un chemin indépendant en amont du filtre. Une somme passive L/R après filtrage introduirait aussi les effets de phase et du délai réglable.

### Réception et mélange

U1 reçoit XLR sur 220 kΩ par branche, RCA et jack sur 100 kΩ, avec 47 kΩ de contre-réaction et deux 100 kΩ fixes vers VMID côté inverseur. Calcul en milieu de bande, AOP idéaux, VMID fixe, faibles impédances de source, occupation symétrique gauche/droite. XLR pilotée symétriquement. Le nombre de prises occupées compte les entrées RCA et jack par canal, même silencieuses si elles restent de faible impédance.

| Prises occupées en plus de la XLR | Gain par source RCA ou jack | Gain différentiel XLR | Gain de mode commun | Réjection calculée |
|---:|---:|---:|---:|---:|
| 0 | — | 0,296 | 0,165 | 5,1 dB |
| 1 | 0,601 | 0,243 | 0,0596 | 12,2 dB |
| 2 | 0,470 | 0,214 | 0 idéal | Limitée en pratique par les tolérances et les sources |

Avec `a = 47/220` et `n` prises, le gain du point chaud est `h = a × (1,94 + a) / (1 + 0,47 n + a)`, celui du point froid vaut `−a`. Le gain différentiel vaut `(h + a)/2`, le gain commun `h − a`. La compensation fixe ne suit donc pas les prises libres.

**XLR débranchée**, les deux réseaux communs chaud et froid relient encore les canaux. Avec une seule source stéréo raccordée, le modèle donne environ 0,611 de gain direct et 0,0095 de couplage vers l’autre voie, soit −36 dB relatifs. Avec le même signal à gauche et à droite, le gain vaut 0,620. À 2 V efficaces, U1 devrait délivrer 1,24 V efficaces. Une sinusoïde centrée sous 3,3 V est limitée à 1,17 V efficaces même avec excursion idéale. La pleine échelle de l’[ES8388 §8.3](https://www.armdesigner.com/download/ES8388_datasheet.pdf#page=31) est voisine de 1 V efficace à AVDD = 3,3 V et PGA nul. Le limiteur DSP intervient après cette saturation.

**Correction proposée.** Recevoir la XLR sur un différentiel indépendant à rapports appariés puis distribuer vers deux sommateurs. Définir niveau ligne ou micro, niveau maximal simultané et réserve avant ADC. Pour 2 V efficaces et une cible de 0,8 V efficace, limiter le gain total à 0,40 pour une source ou 0,20 par source pour deux signaux cohérents égaux. Tester les contacts du combo en XLR, TRS et TS, la référence du blindage au châssis, le bruit avec USB, l’écrêtage et la diaphonie. Rapprocher les boucles de U1, notamment RXL_P avec 27,7 mm cumulés et quatre vias.

## 3 · Extension DMX

[Schéma](../hardware/Volti/sch/Schematic_Volti_Ext_DMX/P1.esch2) · [PCB](../hardware/Volti/pcb/PCB_Volti_Ext_DMX.epcb2) · [CA-IS3098VW, brochage et implantation](https://e.chipanalog.com/Public/Uploads/uploadfile/files/20250818/CAIS30923098datasheetVersion1.13en202412162.pdf#page=4)

Le côté logique reçoit 5V_SYS et D3V3. SEL est relié à VISO pour 5 V isolés. VISO et VISOIN sont reliés. RO inutilisée et NC expliquent les broches 3 et 11 flottantes. J_XLR_DMX est une XLR femelle trois points, 1 = GND_ISO, 2 = B / D−, 3 = A / D+. Les masses sont distinctes dans la netlist.

| U1 | Découplage relevé | Distance alimentation → pastille positive | Action |
|---|---|---:|---|
| 1 / 2 · VCC | C_DMX_5V2 100 nF et C_DMX_5V1 10 µF | 5,79 et 9,08 mm | Placer le 100 nF au contact et le réservoir juste derrière. |
| 7 / 8 · VCCL | C_DMX_VIO 1 µF | 6,61 mm | Rapprocher du couple de broches. |
| 14 / 15 · VISOIN | Réservoir partagé C_ISO1 | 4,53 mm | Ajouter au moins 1 µF local, avec retour court. |
| 16 / 15 · VISO | C_ISO2 100 nF et C_ISO1 10 µF | 5,18 et 4,20 mm | Raccourcir la boucle et vérifier la capacité effective sous tension. |

- DE et /RE sont à D3V3, donc émetteur actif et récepteur inhibé. Le [pilote](../main/led/dmx_controller.cpp) initialise UART2 seulement à la demande. Arrêter les trames laisse le driver connecté. Garantir MARK sur DI pendant reset et démarrage, vérifier la polarisation interne et compléter si nécessaire. Pour une sortie haute impédance, commander DE avec rappel bas. Vérifier les séquences 3,3 V seul et 5 V seul. Le programme vise 250 kbit/s, 8N2, BREAK de 100 µs et MAB de 22 µs. Contrôler au dernier récepteur.
- R_TERM est câblée en permanence. Le texte hérité indique 10 kΩ, le code [C22787](https://www.lcsc.com/product-detail/C22787.html) désigne bien 120 Ω / 100 mW. Avec une autre 120 Ω en bout de ligne, la charge est 60 Ω. À 3,6 V différentiels soutenus, scénario indicatif, chaque 120 Ω dissiperait 108 mW. Un niveau de 3,46 V suffit pour atteindre 100 mW. Définir le montage selon la topologie, vérifier la tension différentielle et déclasser thermiquement la résistance.
- Les pastilles du SM712 sont à environ 21,4 et 22,1 mm des contacts XLR correspondants. Placer D_TVS à l’entrée du câble avec retour court vers GND_ISO. D+ et D− cumulent 33,09 et 32,44 mm avec respectivement deux et un vias. Rapprocher les tracés et garder le même retour.
- Les contours de plans réservent nominalement 5,08 mm entre y = −700 et −900 mil sous U1. Cette distance ne garantit pas l’isolement de l’ensemble. Vérifier le cuivre réellement exporté, les vias, les fixations, le châssis et les deux résidus de plans relevés plus haut.

## 4 · Extension Pots

[Schéma](../hardware/Volti/sch/Schematic_Volti_Ext_Pots/P1.esch2) · [PCB](../hardware/Volti/pcb/PCB_Volti_Ext_Pots.epcb2) · [Lecture des commandes](../main/control/pot_controller.cpp)

- Les deux pistes de chaque [RK09712200MC](https://datasheet.octopart.com/RK09712200MC-ALPS-datasheet-182141097.pdf) sont en parallèle, curseurs compris. Deux pistes nominales de 10 kΩ donnent 5 kΩ entre rails, soit 0,66 mA par axe sous 3,3 V et 1,98 mA pour les trois. Avec 100 nF et une résistance de Thévenin maximale idéale de 1,25 kΩ, constante de temps maximale de 125 µs.
- La loi 15A est logarithmique. Le logiciel attend 47 à 53 % du code ADC à mi-course pour zéro dB. À 15 % du code, la fonction de conversion donne environ **−8,2 dB**. Cette illustration suppose un ADC linéaire et le bon sens de rotation. Choisir une piste linéaire à cran central ou calibrer chaque voie, minimum, milieu, maximum et courbe. Vérifier la saturation de l’ADC en haut de course.
- Sans J_CTRL, les trois ADC restent ouverts sur la Core. Les potentiomètres sont actifs par défaut. Un mouvement apparent de 3 % déverrouille le réglage, puis 1 % suffit. Prévoir détection de présence ou désactivation persistante, vérifier l’absence de dérive et de sauvegardes parasites. SW_SRC est actif bas, rappel interne et 100 nF. Vérifier les appuis brefs face à l’antirebond logiciel.
- Entraxe nominal de 15,24 mm. Vérifier diamètre des boutons, dégagement des doigts, axe et hauteur du poussoir, accessibilité de J_CTRL et maintien mécanique.

## 5 · Intégration et qualification

Les faisceaux directs Audio, Pots et DMX concordent contact par contact. Le [tableau des interfaces](h0/Interfaces.csv) donne les 82 contacts. Le danger vient des connecteurs physiquement interchangeables.

| Connecteurs sur Core | Risque de permutation | Mesure proposée |
|---|---|---|
| J_LED et J_AUDIO_OUT, même 3 points | 5 V sur OUT_L et signal numérique sur AGND | Séries ou détrompages distincts. Marquer la broche 1 et les tensions. |
| J_CTRL et J_AUDIO_IN, même 6 points | Potentiomètres sur les signaux audio, masse sur OUT_R | Détromper et tester les harnais avec contrôle de continuité. |
| J_PWR_IN et J_AMP_OUT, mêmes borniers | Alimentation par la sortie commutée | Distinguer physiquement entrée et sortie, sérigraphier polarité et sens. |

Repartir des contours mesurés pour la façade. Les cibles de [V2_BOM_SPEC.md](../hardware/Volti/V2_BOM_SPEC.md) diffèrent des cartes, notamment Audio annoncée à 55 × 35 mm. D’autres valeurs historiques divergent, dont U5, C_EN, R_EN, R_MCLK et R_LED. Vérifier les modèles 3D, dépassements des jacks et XLR, perçages, trous de centrage USB, visserie, orientation des faisceaux et compatibilité réelle au pas indiqué par le fabricant.

**Contrôle BLE associé aux commandes.** Extrait C++ de sérialisation de [ParameterManager::toJson()](../main/params/dsp_params.cpp) exécuté sur hôte avec les 32 valeurs des descripteurs et un état injecté. 495 octets avec Volti par défaut, 514 avec un nom ASCII de 24 caractères, **528** avec ce nom, EQ grave/médium/aigu à −11,5 dB, PGA 24 dB et volume codec 100. Le [serveur](../main/control/ble_gatt.cpp) limite la notification à MTU − 3. À MTU 517, les 14 derniers octets du troisième exemple sont perdus. Réduire ou segmenter avec versionnement du protocole et vérifier la relecture complète. Aucun échange radio réalisé.

### Ordre de validation proposé

1. **Avant commande** — Traiter la protection et la coupure de puissance, isoler la sortie XLR, figer les niveaux et les faisceaux. Reprendre les défauts DMX et Pots. Confirmer les composants exacts, la mécanique et les règles de fabrication. Répéter la comparaison schéma/PCB, ERC, DRC, format, Gerbers, perçages, pochoir, BOM et placement.
2. **Core révisée, sur banc protégé** — Commencer à faible énergie avec source limitée et charge contrôlée. Tester appuis courts et longs, reset, USB seul, ajout et retrait de VIN, absence de redémarrage spontané, veille et retour de courant. Vérifier les modes 6/7 V, puis étendre uniquement dans les limites démontrées du nouveau montage. Mesurer appel, pointes, chute des rails, températures, arrêt de l’ampli et décharge.
3. **Audio révisée** — Avant tout ampli réel, utiliser une charge de substitution. Mesurer le continu et les transitoires aux sorties, puis 20 Hz–20 kHz, bruit, saturation, THD+N, diaphonie et réjection à 50 Hz et 1 kHz pour chaque occupation des prises. Vérifier la protection P48 sur montage dédié seulement après correction. Confirmer la réponse XLR avec et sans filtrage.
4. **Système** — Vérifier les extensions absentes puis présentes, le repos DMX et sa terminaison sur câble réel, la course EQ, le courant LED, l’antenne dans le coffret et la stabilité A2DP + BLE. Relever les défauts audio sous charge et l’état du tas. Archiver les mesures par révision.

Aucun changement de CAO ou de firmware, aucun build ESP-IDF, flash ou essai électrique durant cette revue. Les valeurs calculées servent à dimensionner les essais.
