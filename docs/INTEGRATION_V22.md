# Volti V2.2 · Intégration expérimentale du 18 décembre 2026

**Fabrication et branchement sur batterie suspendus.** Cette variante du [projet EasyEDA Pro](../hardware/Volti/Volti.eprj3) traite les quatre cartes de la [revue V2.1](REVUE_CARTES_V2_1.md). Elle exige des modules externes encore à dimensionner. Les plans et la BOM H0 décrivent uniquement la révision précédente.

## Core et commande de l’ampli

Hypothèse de conception retenue pour J_PWR_IN, de 9 à 12,6 V sur une branche protégée. D_TVS_IN devient une [Littelfuse SMBJ15A, C83846](https://www.lcsc.com/product-detail/C83846.html). Son écrêtage annoncé de 24,4 V au courant d’essai ne définit pas la tension admissible de la carte. Vérifier les transitoires réels, la polarité et la coordination fusible, TVS et source. F1 reste à 7 A, son calibre doit être revu selon les charges de la Core et les conducteurs.

**48 V direct interdit**, y compris sur J_AMP_SW. Pour une enceinte 48 V, alimenter la Core via un convertisseur protégé vers 12 V qualifié à la tension maximale du pack chargé et aux transitoires. Pour une future 2S, étudier un convertisseur élévateur vers 12 V, la consommation en veille et la marge de courant à batterie basse. Prévoir protection et charge adaptées au pack. Ces deux alimentations restent à concevoir.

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

### Faisceau J_LINE de la Core

J_LINE sert à la sortie XLR large bande. En mode deux voies, les deux canaux du codec ES8388 alimentent déjà les voies grave et aiguë. Pour la reprise, étudier un DAC I2S tel que le PCM5102A, puis le transformateur vers J_ISO. Aucun modèle de DAC n’est arrêté. Le raccordement de VIN_OK sur ce faisceau est provisoire. Étudier un superviseur intégré à la Core pour que l’ampli puisse démarrer même sans extension XLR.

| Contact | Fonction |
|---|---|
| 1 | WS GPIO25 |
| 2 | BCK GPIO5 |
| 3 | Données mono dupliquées I2S1 GPIO22 |
| 4 | GND numérique |
| 5 | VIN_OK vers GPIO33, logique 3,3 V |
| 6 | GND numérique |

Le superviseur externe reste à réaliser. Il doit signaler la présence de la source indépendamment du 5 V USB dès l’initialisation, revenir à zéro à la perte de VIN et éviter toute injection sur ESP32 éteint. Sans VIN_OK, la REV3 inhibe le maintien et la fermeture du contact. Ne jamais appliquer le pack sur cette broche. Réserver GPIO33 à cette entrée. Ne pas activer le potentiomètre de volume général.

Le contour passe à environ 90 × 54,1 mm. Revalider perçages, façade, dégagement antenne et faisceau. J_LINE partage encore une empreinte avec J_CTRL. Détromper physiquement les faisceaux, notamment alimentation, LED et audio, avant mise sous tension.

## Audio

Le DSP produit du mono large bande en amont du filtre deux voies. Les traitements communs et le volume restent partagés. Prévoir un DAC I2S externe alimenté séparément et un transformateur de ligne adapté. Raccorder uniquement le secondaire flottant à J_ISO sur Audio. Le contact 1 va à XLR OUT 3 (froid), le 2 à XLR OUT 2 (chaud). XLR OUT 1 reste au châssis. Sans ce module, XLR OUT reste muette. J_OUT_LINE conserve les deux canaux destinés à l’ampli. Mesurer horloges, pertes DMA, niveau, déphasage et bande passante du module.

L’entrée XLR utilise les condensateurs 100 nF / 100 V et un sommateur compensé. Mesurer les paires de condensateurs et les résistances avant assemblage. Le modèle petit signal à 1 kHz prévoit environ 49, 58 et 61 dB de rejet nominal selon que zéro, une ou deux autres entrées sont occupées. Vérifier les dispersions réelles et la saturation du codec. L’entrée ne bénéficie pas de l’isolation de la sortie. Aucune tenue P48 démontrée. Vérifier les protections hors tension et les branchements à chaud sur banc dédié avant connexion à une console.

## DMX et Pots

DI reçoit un rappel haut de 10 kΩ, C_VISO passe à 1 µF. R_TERM 120 Ω est exclue de la BOM par défaut. Vérifier terminaison et dissipation sur câble réel. Les condensateurs et le TVS ont été déplacés. Contrôler le retour isolé sur Gerbers et au montage.

Les trois [ALPS RK0971210DBH](https://tech.alpsalpine.com/e/products/detail/RK0971210DBH/) linéaires à cran central sont à approvisionner manuellement. Confirmer entraxes, axe, empreinte et course ADC. Activer les commandes par `pots 1` puis `save`. Une configuration NVS existante reste prioritaire.

## Qualification restante

Reprendre les essais de la revue, notamment USB seul avec extensions et retour VIN, charges LED, découplage du codec, veille et thermique. Contrôler les avertissements ERC et les attributs de commande, réexporter BOM, placement, Gerbers et perçages après validation des empreintes. Aucun essai électrique ni flash effectué.
