# H1 — Présélection de l’alimentation Core V2.2

15 décembre 2026 · [Suivi](SUIVI.md) · [Diagnostic et essais](H0_H1.md) · [Calculs Python](../tools/h1_power.py)

**Statut** — Étude avant schéma. Les valeurs suivantes définissent un montage à évaluer. La V2.1 reste inchangée et sa TVS 51 V exclut l’usage prévu sur pack chargé. Ne pas commander cette présélection comme une BOM validée.

## Choix qui changent le circuit

- **6 V au bornier** — Conserver cette exigence de la V2.1 tant qu’elle n’est pas revue. Une diode série et un simple abaisseur ne garantissent pas 5 V à 6 V. Si 6 V doit alimenter toutes les fonctions, étudier en priorité un abaisseur-élévateur [LT8210](https://www.analog.com/en/products/LT8210.html) régulé à 5 V, sans mode traversant. Il démarre à partir de 4,5 V et accepte 100 V, mais nécessite quatre MOSFET externes et une protection supplémentaire sous −40 V. À 6 V en mode réduit, une autre possibilité est de garantir seulement les rails 3,3 V et de couper les extensions. Vérifier la tension minimale réelle de U5 et U6, adapter les seuils UV et le signal PG.
- **Si la pleine charge débute à 7 V ou davantage** — Préférer pour les essais le LMR38020FDDAR, avec moins de composants de puissance. À 7 V la marge calculée de 0,909 V doit encore couvrir le décrochage à chaud. À 12 V la marge dépasse 5,99 V. Ne pas annoncer 7 V garantis sur ce seul calcul.
- **Ampli** — Les calculs ci-dessous supposent une branche ampli distincte. Prévoir IO19 vers une interface de commande inactive au reset. Ne pas retirer J_AMP_OUT sans décision. Si la puissance traverse la Core, reprendre F1, connecteurs, transistors, shunt, limitation de courant, cuivre et thermique avec le courant crête, la capacité et la tension maximale de l’ampli. Aucun choix de module ampli n’est présumé.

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
| UV | 2 × 1 MΩ / 220 kΩ | Chute au plus bas 4,941 V, redémarrage au plus haut 5,474 V. Avec la diode à 0,8 V, démarrage à 6 V non garanti. Recalculer si mode réduit. |

Les ponts seuls consomment 50,5 µA à 60 V. Le courant VIN à l’arrêt peut atteindre 25 µA dans les conditions de la fiche. Pour viser 100 µA, couper le contrôleur via SHDN, comptabiliser les autres broches, les fuites et la commande du bouton. Éviter les essais de redémarrage automatiques sur défaut permanent. Le BMS reste responsable de la décharge profonde.

## Conversion et changements de nets à contrôler sur copie

La [fiche LMR38020](https://www.ti.com/lit/ds/symlink/lmr38020.pdf), tableaux 6-1 et 9-1, donne un point de départ à 400 kHz. **Ne pas remplacer U4 à brochage constant.**

| U4 | V2.1 | Cible LMR38020FDDAR |
|---|---|---|
| 1 et pad 9 | GND | GND, retour court du découplage |
| 2 | VIN_PROT | EN, tension toujours comprise entre GND et VIN |
| 3 | EN | VIN_PROT, découplage local 100 nF et 4,7 µF effectifs à vérifier |
| 4 | Sans net exporté | RT/SYNC vers GND, 64,9 kΩ selon le tableau TI, équation approchée 65,86 kΩ |
| 5 | FB | R_FBT 100 kΩ et R_FBB 24,9 kΩ à 0,1 %. Réexaminer C_FF. |
| 6 | VCC et C_VCC | PG à drain ouvert, retirer C_VCC de cette broche. Vérifier le niveau hors tension avant liaison à D3V3. |
| 7 et 8 | BOOT et SW | C_BOOT 100 nF entre les deux, L1 vers 5V_MAIN |

Sortie calculée de 4,933 à 5,099 V en FPWM, hors ondulation et transitoires. Essayer 15 µH blindée avec saturation au-delà de la limite crête maximale de 3,8 A à chaud et 3 × 22 µF en sortie. À 75 V, 1,6 A et 400 kHz, crête estimée 2,00 A. Cas de sensibilité à 12 µH et 320 kHz, 2,22 A pour une limite haute interne minimale de 2,6 A. Vérifier aussi limite vallée, capacité sous polarisation, temps minimal de conduction, stabilité, bruit audio et échauffement.

**Calcul de chute** — Le script résout I × (VIN − 0,8 − 0,12 × I) = Vsortie_max × Icharge / 0,85. Hypothèses de sensibilité et non garanties constructeur. À 6 V sous 0,7 A, marge avant convertisseur de 2 mV. À 6 V sous 1,6 A, déficit de 131 mV. À 7 V sous 1,6 A la diode dissiperait 1,28 W. Les courants obtenus en déficit représentent la demande théorique.

## USB, LED, DMX et mise en marche

- Remplacer le couplage D_OR1/D_OR2 par une sélection prioritaire de 5V_MAIN vers 5V_SYS, par exemple [TPS2121](https://www.ti.com/product/TPS2121). Limiter séparément VBUS selon le port. U8 reste sur 5V_USB. Bloquer tout retour vers le PC et vérifier les transitions avec et sans batterie. Les 700 mA du scénario de démarrage ne sont pas un droit de tirage USB.
- Dériver J_LED.1 et J_DMX.1 de 5V_MAIN avant le sélecteur. Deux [TPS2553](https://www.ti.com/lit/ds/symlink/tps2553.pdf), EN actif haut avec rappel bas. Équations 1 et 3 avec R_ILIM ±1 %. LED 47,5 kΩ, limitation estimée de 494 à 616 mA. DMX 68,1 kΩ, 343 à 439 mA. Avec 700 mA de base, cumul au seuil haut de 1,755 A. Mesurer l’appel et les courants de retour à IN nul. Le sélecteur USB ne protège pas ces branches.
- **Premier essai à 7 pixels** de 60 mA, soit 420 mA. Huit pixels ne laisseraient que 14 mA au seuil bas. Pour le grand bandeau, supprimer physiquement le +5 V du câble Core et inhiber DATA si le bandeau est éteint. Contrôler U7 et le risque de réinjection par J_DMX.2 et TX.
- Séparer l’autorisation matérielle de marche et la détection PG. Si le PC maintient D3V3, PG absent doit interdire l’ampli, même avec IO19 haut. Au retrait VIN, effacer l’autorisation et décharger EN. Le retour VIN seul ne doit pas réarmer. Valider le bouton basse tension, IO4, IO19 et IO21 avec le firmware avant H2.

## Ce qui reste à prouver

Relever courant de défaut, tension réelle, câble et masses de chaque installation limite. Choisir la branche 6 V et l’architecture ampli avant modification des connecteurs. Vérifier les tensions différentielles du contrôleur au débranchement, puis choisir TVS, fusible, MOSFET, rampe et commande de veille. Les [essais du diagnostic](H0_H1.md) et le contrôle net par net restent requis. Aucun prix fournisseur, résultat thermique ou résultat de simulation dynamique n’est présumé.
