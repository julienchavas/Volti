# H1 — Présélection de l’alimentation Core V2.2

15 décembre 2026 · [Suivi](SUIVI.md) · [Diagnostic et essais](H0_H1.md) · [Calculs Python](../tools/h1_power.py)

**Statut** — Étude avant schéma. Les valeurs suivantes définissent un montage à évaluer. La V2.1 reste inchangée et sa TVS 51 V exclut l’usage prévu sur pack chargé. Ne pas commander cette présélection comme une BOM validée.

## Décisions du 15 décembre 2026

Julien demande un bouton momentané unique qui allume et éteint toute l’enceinte. La Core commande la **coupure physique de la puissance ampli**. Un simple MUTE laisserait l’ampli alimenté. La Core doit démarrer en mode réduit à 6 V au bornier et tenir la pleine charge dès 7 V. La cible haute proposée reste 60 V continus pour les sources prévues à au moins 54 V.

### Architecture de commande retenue pour l’étude

```text
Source protégée ┬→ protection Core → maintien → U4 → logique et audio
                └→ protection ampli → commutation et précharge → J_AMP_OUT
                                              ↑
Bouton → mémoire de marche → Core (IO19) → autorisation matérielle
                                              ↑
                               VIN_OK, rails, plage ampli et défauts
```

La commande appartient à la Core. La branche de puissance est distincte du chemin de U4, sans décision imposée sur le nombre de PCB. Conserver J_AMP_OUT comme sortie commutée dans l’étude. Prévoir un étage sur Core si cuivre, thermique et encombrement le permettent, sinon déporter uniquement cet étage. La branche ampli doit avoir sa propre protection d’inversion, de surintensité et de surtension adaptée au module. Elle ne bénéficie pas du LTC4368 de la branche Core. Ne jamais supposer que l’ampli accepte 60 V. Si nécessaire, intercaler une conversion adaptée ou interdire la mise sous tension hors plage.

| État | Condition et comportement |
|---|---|
| Arrêt | Les deux branches de puissance sont coupées. Seuls la veille du bouton et, le cas échéant, le service USB restent actifs. Résistance de rappel à l’arrêt au niveau de la commande de puissance. |
| Appui | Un nouvel appui arme le maintien même sans USB. IO4 prend le relais. IO21 détecte le bouton. Attendre le relâchement avant d’accepter un appui long. |
| Marche réduite à 6 V | Allocation proposée de 0,70 A pour logique et audio. LED et DMX hors tension, données inhibées. Ampli utilisable uniquement si son alimentation le permet. Définir alors la limite de puissance audio du module. |
| Pleine charge dès 7 V | Budget de 1,60 A en sortie de U4 en plus de la branche ampli. Autoriser les extensions seulement après stabilisation du rail et confirmation de la tension au bornier. |
| Démarrage ampli | IO19 demande la précharge après initialisation du codec. Attendre une montée effective de la tension ampli avant de libérer MUTE ou de remonter progressivement le gain numérique. Les 300 ms actuelles précèdent la commande, elles ne valident pas la fin de précharge. |
| Appui long ou commande d’arrêt | Conserver les 2 s actuelles pour le bouton. Jouer le son d’arrêt et enregistrer les réglages, mettre en sourdine, couper IO19 et la précharge, puis libérer IO4. Vérifier la décharge réelle au lieu de présumer que les 250 ms actuelles suffisent. |
| USB seul, reset ou perte VIN | Inhiber matériellement la puissance ampli, même si IO19 reste haut. Effacer l’autorisation sur perte VIN ou défaut. Interdire tout redémarrage par simple retour VIN. Sous USB, réarmer la surveillance après arrêt. |

**Contrat électrique proposé** — Interrupteur de puissance actif seulement si mémoire de marche, IO19, source valide, rails logiques valides, tension ampli compatible et absence de défaut sont simultanément vrais. Le chemin de précharge est soumis aux mêmes interdictions. Bloquer les retours de courant par des MOSFET dos à dos et vérifier les chemins parasites par les entrées audio. Prévoir coupure matérielle sur défaut, temporisation maximale de précharge et maintien en arrêt si la charge ne monte pas. Ne pas utiliser PG de U4 seul comme présence batterie ou validation de l’ampli.

**Dimensionnement paramétrique** — Pour 20 mΩ au total à chaud, les transistors dissipent 0,08 W à 2 A, 0,50 W à 5 A et 2 W à 10 A. À 10 A, tenir 1 W impose 10 mΩ au total. Ajouter les pertes de connectique et de cuivre. À 60 V, 1 000 / 4 700 µF représentent 1,80 / 8,46 J stockés et 30 / 141 ms au minimum à 2 A constants sans consommation. Une charge linéaire idéale depuis une tension fixe dissipe autant d’énergie dans le trajet série. Vérifier l’aire de fonctionnement sûre, l’appel répété à chaud et le courant du module pendant le démarrage. Ces valeurs sont des scénarios, aucun calibre ampli n’est acquis.

### Passage du mode réduit à la pleine charge

Proposition de prototype avec une consigne fixe de 4,922 V. À 6 V accepter un décrochage limité du buck si les deux rails 3,3 V restent régulés. Prévoir une détection séparée de la tension du bornier, protégée contre inversion et surtension, et un contrôle de 5V_MAIN. Viser l’autorisation des extensions à 6,90 V ±0,05 V en montée et leur retrait à 6,60 V ±0,05 V en descente, seuils de conception à qualifier. Le fonctionnement dans cette bande doit être essayé avec les charges réelles. En cas d’affaissement, délester et bloquer les tentatives répétitives. Mesurer également la chute du câble quand l’ampli démarre.

Conserver au moins 4,30 V sur 5V_SYS comme critère de prototype sous 0,70 A, dont 0,50 A pour le numérique. Réserver 0,10 V au sélecteur et aux pistes. Vérifier [AP2114H](https://www.diodes.com/datasheet/download/AP2114.pdf) et [TPS7A20](https://www.ti.com/product/TPS7A20), y compris les pointes radio. À tension réduite, PG peut tomber sans perte des 3,3 V. Surveiller directement les rails. Distinguer VIN_OK, autorisation extensions et autorisation ampli. Le [firmware actuel](../main/control/power_controller.cpp) ne réalise pas encore cet enchaînement.

## Entrée de la branche Core

Chemin étudié pour une source à la fois, bloc ou pack avec sa protection au départ. Cible haute 60 V continus au bornier, chargeur et ondulation compris. Un pack de 14 éléments à 4,2 V atteint 58,8 V.

```text
J_PWR_IN.1 → F1 → VIN_FUSE ──→ diode série → VIN_SENSE → paire NMOS → shunt → VIN_PROT
                      │                         │          ↑           │        │
                TVS bidirectionnelle            └──── LTC4368-2 ───────┴────────┘
                      │                                                         │
                     GND                                                  C_BULK et U4
```

| Fonction | Présélection et limites |
|---|---|
| Fusible DC | Référence ouverte. Choisir le pouvoir de coupure selon le courant de défaut du pack, la tension DC et le câblage. Vérifier courbe temps/courant et énergie admissible de la TVS. Ne pas reconduire automatiquement le 7 A. |
| Écrêtage au bornier | [SMBJ60CA](https://www.littelfuse.com/assetdocs/tvs-diodes-smbj-series-datasheet?assetguid=ba555e99-a12d-4f72-a0b6-86b06c67171e) comme contre-exemple. 96,8 V à 6,2 A laissent 3,2 V avant les 100 V du contrôleur. Insuffisant pour conclure avec inductances parasites, température et courant inconnus. Fixer la forme d’onde et viser moins de 90 V à VIN_SENSE, moins de 75 V à VIN_PROT. Vérifier aussi les pointes négatives. |
| Inversion | [STPS10200SF](https://www.st.com/en/diodes-and-rectifiers/power-schottky-high-temperature/products.html) 200 V comme candidate série pour isoler le contrôleur d’une inversion à −60 V. Vérifier fuite à chaud, tension négative résiduelle, dissipation et retour via masses USB/audio. Une inversion avec masse commune reste un risque même avec la diode. |
| Protection active | [LTC4368IMS-2](https://www.analog.com/media/en/technical-documentation/data-sheets/LTC4368.pdf), deux NMOS dos à dos, défaut de surintensité verrouillé. Limites de service 2,5 à 60 V, protection −40 à +100 V. Ne pas interpréter le seuil OV calculé au-delà de 60 V comme une plage de fonctionnement étendue. Vérifier VOUT et SENSE ≤ 80 V et VIN − VOUT ≥ −60 V, en particulier lors d’un retrait brusque avec sortie chargée. |
| Mesure | Shunt 15 mΩ ±1 % Kelvin, 0,5 W à étudier. À VOUT = VIN, seuil 40 à 60 mV soit 2,64 à 4,04 A. En court-circuit à VOUT nul, 30 à 70 mV dans les conditions de la fiche, soit 1,98 à 4,71 A. Le disjoncteur coupe après détection, il ne régule pas l’appel de courant. |
| NMOS et capacité | Viser 150 V pour les NMOS et 100 V pour C_BULK 22 µF et les céramiques après coupure. Vérifier RDS(on) sous commande réelle et aire de fonctionnement sûre à chaud. Pour 32 µF effectifs à 60 V, énergie stockée 57,6 mJ, rampe linéaire de 5 ms donnant 0,384 A hors buck. Temporiser la charge aval jusqu’à la fin de rampe. Dimensionner la grille avec les courbes des MOSFET retenus. |

**Seuils indépendants** sur VIN_SENSE après diode. Résistances à 0,1 %, chaque résistance haute répartie entre plusieurs boîtiers adaptés en tension. Pour le LTC4368, seuils internes de 492,5 à 507,5 mV, fuite ±10 nA, hystérésis UV maximale de 32 mV. Calcul statique hors dérive additionnelle et fuite du PCB.

| Fonction | Haut / bas | Résultat |
|---|---|---|
| OV | 2 × 1,27 MΩ / 20 kΩ | Montée 62,890 à 65,114 V. Marge dynamique de 9,886 V avant 75 V au dernier seuil. |
| UV | 2 × 1 MΩ / 249 kΩ | Chute au plus bas 4,420 V, redémarrage au plus haut 4,902 V. À 6 V avec 0,8 V de chute, marge de démarrage statique de 298 mV. Vérifier la chute supplémentaire vers U4 pendant une extinction. |

Les ponts seuls consomment 50,1 µA à 60 V. Le courant VIN à l’arrêt peut atteindre 25 µA dans les conditions de la fiche. Pour viser 100 µA, couper le contrôleur via SHDN, comptabiliser les autres broches, les fuites et la commande du bouton. Éviter les essais de redémarrage automatiques sur défaut permanent. Le BMS reste responsable de la décharge profonde.

## Conversion et changements de nets à contrôler sur copie

La [fiche LMR38020](https://www.ti.com/lit/ds/symlink/lmr38020.pdf), tableaux 6-1 et 9-1, donne un point de départ à 400 kHz. **Ne pas remplacer U4 à brochage constant.**

| U4 | V2.1 | Cible LMR38020FDDAR |
|---|---|---|
| 1 et pad 9 | GND | GND, retour court du découplage |
| 2 | VIN_PROT | EN, tension toujours comprise entre GND et VIN |
| 3 | EN | VIN_PROT, découplage local 100 nF et 4,7 µF effectifs à vérifier |
| 4 | Sans net exporté | RT/SYNC vers GND, 64,9 kΩ selon le tableau TI, équation approchée 65,86 kΩ |
| 5 | FB | R_FBT 100 kΩ et R_FBB 25,5 kΩ à 0,1 %. Réexaminer C_FF. |
| 6 | VCC et C_VCC | PG à drain ouvert, retirer C_VCC de cette broche. Vérifier le niveau hors tension avant liaison à D3V3. |
| 7 et 8 | BOOT et SW | C_BOOT 100 nF entre les deux, L1 vers 5V_MAIN |

Sortie calculée de 4,840 à 5,003 V en FPWM, hors ondulation et transitoires. Essayer 15 µH blindée avec saturation au-delà de la limite crête maximale de 3,8 A à chaud et 3 × 22 µF en sortie. À 75 V, 1,6 A et 400 kHz, crête estimée 1,99 A. Cas de sensibilité à 12 µH et 320 kHz, 2,21 A pour une limite haute interne minimale de 2,6 A. Vérifier aussi limite vallée, capacité sous polarisation, temps minimal de conduction, stabilité, bruit audio et échauffement.

**Calcul de chute** — Le script estime le courant demandé avec 85 % de rendement, 120 mΩ de chemin amont et une chute de diode de 0,8 ou 1 V. Le plafond de sortie est approché par VIN_U4 × 5 / (5 + 0,30) − I_charge × (0,303 + 0,065). Le temps de conduction maximal de 5 µs et les 303 mΩ internes sont typiques, les 65 mΩ de bobine sont une hypothèse. Ce modèle de sensibilité ne garantit ni le démarrage ni la marge thermique.

| Bornier et charge | Critère avant sélecteur | Marge avec diode 0,8 V | Marge avec diode 1 V |
|---|---|---:|---:|
| 6 V, 0,70 A | 4,40 V en mode réduit | +157 mV | −36 mV |
| 7 V, 1,60 A | Tenir la consigne haute de 5,003 V | +80 mV | −115 mV |

**Comparaison avec une protection active.** En remplaçant la diode par un trajet résistif supplémentaire de 40 mΩ à chaud, soit 160 mΩ au total, les marges théoriques avant décrochage passent à 897 mV à 6 V et 802 mV à 7 V. Ce sont des réserves de régulation, la sortie reste plafonnée par la consigne. Cette variante est prioritaire pour la recherche de composants. Vérifier en particulier que l’entrée du LTC4368 ne verra jamais −60 V, y compris pendant une inversion à chaud.

**La diode série reste à qualifier.** À 7 V elle dissiperait 1,25 W dans le premier scénario. Vérifier Vf à froid et les résistances à chaud. Si la marge ne tient pas, privilégier une protection d’inversion active à faible chute compatible avec −60 V et les transitoires. Conserver en repli une conversion abaisseur-élévateur. Vérifier aussi la tension minimale au bout du câble LED et sur la carte DMX à partir de 4,840 V.

## USB, LED, DMX et mise en marche

- Remplacer le couplage D_OR1/D_OR2 par une sélection prioritaire de 5V_MAIN vers 5V_SYS, par exemple [TPS2121](https://www.ti.com/product/TPS2121). Limiter séparément VBUS selon le port. U8 reste sur 5V_USB. Bloquer tout retour vers le PC et vérifier les transitions avec et sans batterie. Les 700 mA du scénario de démarrage ne sont pas un droit de tirage USB.
- Dériver J_LED.1 et J_DMX.1 de 5V_MAIN avant le sélecteur. Deux [TPS2553](https://www.ti.com/lit/ds/symlink/tps2553.pdf), EN actif haut avec rappel bas. Équations 1 et 3 avec R_ILIM ±1 %. LED 47,5 kΩ, limitation estimée de 494 à 616 mA. DMX 68,1 kΩ, 343 à 439 mA. Avec 700 mA de base, cumul au seuil haut de 1,755 A. Mesurer l’appel et les courants de retour à IN nul. Le sélecteur USB ne protège pas ces branches.
- **Premier essai à 7 pixels** de 60 mA, soit 420 mA. Huit pixels ne laisseraient que 14 mA au seuil bas. Pour le grand bandeau, supprimer physiquement le +5 V du câble Core et inhiber DATA si le bandeau est éteint. Contrôler U7 et le risque de réinjection par J_DMX.2 et TX.
- Séparer l’autorisation matérielle de marche et la détection PG. Si le PC maintient D3V3, PG absent doit interdire l’ampli, même avec IO19 haut. Au retrait VIN, effacer l’autorisation et décharger EN. Le retour VIN seul ne doit pas réarmer. Valider le bouton basse tension, IO4, IO19 et IO21 avec le firmware avant H2.

## Ce qui reste à prouver

Relever courant de défaut, tension réelle, câble et masses de chaque installation limite. Relever la plage ampli, les courants continu et crête, la capacité et la commande de sourdine avant de choisir les composants de puissance et le bornier. Vérifier les tensions différentielles du contrôleur au débranchement, puis choisir TVS, fusible, MOSFET, rampe et commande de veille. Les [essais du diagnostic](H0_H1.md) et le contrôle net par net restent requis. Aucun prix fournisseur, résultat thermique ou résultat de simulation dynamique n’est présumé.
