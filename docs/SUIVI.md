# Volti — Suivi de la campagne V2.2

**18 décembre 2026 · H1 en cours · Dernière CAO de référence V2.1**
Point d’entrée commun aux postes et aux agents. Le [plan](ORCHESTRATION.md) décrit les responsabilités. Ce fichier consigne l’avancement réel. Les états concernent cette campagne, indépendamment des fonctions déjà présentes en V1 ou V2.

## Révision expérimentale V2.2 du 18 décembre

Voir [le câblage et les limites](INTEGRATION_V22.md). Le prototype est inchangé. Contrôle EasyEDA Pro après reconstruction des plans, DRC nul et aucune liaison restante pour les quatre PCB. La comparaison des groupes Protel2 avec les pastilles connectées donne 306 broches Core, 147 Audio, 40 DMX et 34 Pots sans différence. Les 79 avertissements ERC se répartissent en 73 objets hors grille, 4 broches flottantes et 2 correspondances de référence. Aucun feu vert de fabrication. Les lignes du plan H0 et H1 ci-dessous restent l’historique de la référence V2.1.

## Logiciel expérimental du 18 décembre

Sélectionner `-DBOARD_VOLTI_REV=3` pour la nouvelle Core ESP32. La valeur par défaut reste 1. GPIO33 doit recevoir VIN_OK actif haut dès le démarrage. La perte de VIN coupe la commande de l’ampli et le maintien. Sous USB, relâcher puis appuyer pour réarmer. GPIO22 fournit le mono avant filtrage deux voies, avec BCK et WS communs au codec. Vérifier les horloges et les pertes DMA à 44,1 et 48 kHz. Les potentiomètres deviennent optionnels par défaut dès REV2, sans écrasement de la NVS. DMX démarre au repos haut.

BLE conserve le JSON historique jusqu’à 509 octets puis utilise `v=2` et un tableau `p` dans l’ordre des descripteurs. Décodeurs adaptés dans le tuner et la WebApp v2. Les clients anciens peuvent ignorer ce format. Test hôte `python3 tests/state_json_test.py` réussi (495 et 336 octets). Compiler aussi `tests/dsp_fx_test.cpp` avec `-DA2DP_DSP_ENABLE_LINE_OUT=1 -I main` pour vérifier la ligne. Onze tests réussis, builds ESP32 REV1/2/3 et APK debug réussis. Build S31 bloqué dans BluetoothA2DPCommon.cpp (cfg.mode). Aucun flash ni essai radio.

## Reprendre en cinq minutes

1. Lire [les règles](../AGENTS.md), [le contexte](../CONTEXT.md) et ce fichier. Vérifier la branche et les modifications locales avec `git status -sb`, puis `git log -3 --oneline -- docs/SUIVI.md`. Une autre machine ne reçoit que les commits transférés. Ne pas écraser un travail local.
2. Relire le dernier jalon et le lot en cours. Vérifier les décisions encore ouvertes auprès de l’utilisateur si elles bloquent le lot. Pour le raisonnement délégué, Astra 6.3 medium, high uniquement sur blocage ou répétition.
3. Pour H1, lancer `python3 tools/h1_power.py` depuis la racine (Python 3, bibliothèque standard). Rapprocher les valeurs de [l’étude H1](H1_ALIMENTATION.md) et de la [BOM H0](h0/BOM.csv). Pour la CAO, suivre le [guide EasyEDA](../hardware/EASYEDA_CLI_GUIDE.md). Vérifier que le projet est libre sur le poste et coordonner les autres agents. Un seul rédacteur CAO, tous PCB confondus.
4. Mettre à jour ce fichier à chaque décision, transfert ou arrêt. Inscrire date, lot, auteur, preuves, limites, fichiers en cours et prochaine opération. Actualiser aussi CONTEXT.md selon AGENTS.md. Commiter ensemble code, preuves utiles et suivi. Aucun push automatique.

## Où reprendre

**Décisions de Julien, 15 décembre 2026** — Un bouton momentané, coupure réelle de l’alimentation ampli commandée par la Core. Mode réduit à 6 V, pleine charge à partir de 7 V au bornier. L’implantation physique de la branche ampli reste ouverte.

**Prochaine action** — Qualifier la chute de la protection à 6 et 7 V. La [variante H1](H1_ALIMENTATION.md) utilise 249 kΩ en bas du pont UV et 25,5 kΩ en bas de FB. La marge de 80 mV à 7 V sous 1,60 A disparaît dans le scénario à 1 V de chute de diode. Identifier une protection active tenant l’inversion à chaud. Avec 40 mΩ supplémentaires à la place de la diode, la simulation statique donne 802 mV de marge à 7 V. Pour dimensionner J_AMP_OUT, obtenir plage de tension, courant continu et crête, capacité d’entrée et MUTE du module. Conserver la coupure de puissance même avec MUTE.

- **Dernier état** — Étude électrique et calculs, aucune édition CAO H1 engagée. La GUI utilisateur occupait le projet lors du dernier relevé. Les différences locales de manifeste et d’unité Core ont été laissées intactes. Aucune session CLI à reprendre.
- **Référence portable** — `a451358` pour la CAO de départ, `8a71835` pour le [diagnostic H0/H1](H0_H1.md). Voir [les 82 contacts](h0/Interfaces.csv) et les 176 repères de la BOM. Les archives locales de H0 sont facultatives. Pour retrouver les sources sur une autre machine, extraire `git archive a451358 hardware/Volti` dans un dossier de travail distinct. Les métadonnées et unités locales peuvent différer.
- **Avant intégration** — Examiner `git diff a451358 -- hardware/Volti` et les fichiers non suivis. N’éditer que la V2 dans `hardware/Volti/sch/Schematic_Volti_Core/` pour H1. Laisser la V1 intacte. Aucune modification du PCB tant que les interfaces ne sont pas stabilisées.

## Matériel

| Lot | État | Critère restant ou preuve |
|---|---|---|
| H0 · référence | Terminé sur copie | 509 broches concordantes, 4 DRC sans violation, 79 avertissements ERC à suivre par lot |
| H1 · alimentation | En cours | Voir la liste ci-dessous |
| H2 · module et faisceaux | À faire | Choix mémoire, GPIO, VIN_OK, commande ampli, détrompages et antenne |
| H3 · audio | À faire | P48, XLR, niveaux, mélange et sortie L/HF |
| H4 · DMX et Pots | À faire | Repos, isolation, alimentation parasite et loi des potentiomètres |
| H5 · PCB | À faire | Placement, retours, contraintes de routage, DRC et mécanique des quatre cartes |
| H6 · coût et fabrication | À faire | Devis à quantité égale, substitutions et contrôle du dossier fabricant |
| H7 · banc | À faire | Mesures par révision et configuration, transitoires et thermique inclus |

### H1 · étapes

- [x] Relever les limites V2.1 et les besoins confirmés. Blocs et batteries, au moins 54 V, USB de service, petit bandeau sur Core et grand bandeau externe.
- [x] Comparer les solutions d’entrée et calculer les tolérances, la marge à basse tension et les seuils LED/DMX.
- [x] Fixer les modes 6/7 V et la coupure ampli par la Core. Séquence proposée dans le document H1, à réaliser et tester.
- [ ] Qualifier la protection selon la source et choisir les composants de coupure ampli. Vérifier si l’étage peut rester sur la Core.
- [ ] Vérifier à froid et à chaud le démarrage, la veille, le courant d’appel, l’aire de fonctionnement sûre et les transitoires. Définir les références et empreintes manquantes.
- [ ] Éditer sur copie les pages Protection_V2_1 et Alimentation, puis les interfaces associées. Enregistrer et comparer les nets modifiés. Produire ERC et revue visuelle avant transfert à H2/H5.
- [ ] Intégrer après vérification des écarts locaux. Reporter les mesures physiques en H7.

## Logiciel

| Domaine de la campagne | État | Prochain contrôle |
|---|---|---|
| Alimentation et cartes | Dépend de H1/H2 | USB seul, maintien, perte de VIN, réarmement, esp32 et esp32s31 |
| Audio, DSP et Bluetooth | À revoir | Gains, stabilité, mémoire, A2DP et BLE simultanés |
| Paramètres et BLE | À revoir | Contrats §0.1 de CONTEXT, compatibilité NVS, toJson ≤ 514 octets |
| LED, DMX et Pots | Dépend de H1/H4 | Courant selon alimentation, démarrage et extensions absentes |
| WebApp v2 et Android | Coordination requise | Vérifier les contrats et tests réels avec le responsable de l’application |
| OTA | Contrat existant | [Partitions, reprise et rollback](OTA.md) |

## Journal de passation

| Date | Auteur | Jalon et preuves |
|---|---|---|
| 2026-12-15 | Codex | H0 sur copie et diagnostic H1, commit 8a71835. Aucun essai au banc. |
| 2026-12-15 | Codex | H1, présélection et calculs Python. Aucun build, flash ou changement CAO. Crédits indisponibles. |
| 2026-12-15 | Julien et Codex | Bouton unique, coupure réelle ampli, modes 6/7 V. Calculs de décrochage et de précharge mis à jour. Aucun changement CAO ou firmware. |
| 2026-12-18 | Codex | [Revue des quatre cartes V2.1](REVUE_CARTES_V2_1.md) sur copie via MCP. 509 broches concordantes, 79 avertissements ERC, DRC et liaisons restantes à zéro. Priorité à H1 et à la protection P48 de H3. Aucune modification CAO ou firmware, aucun essai au banc. |

Revue du 18 décembre menée par Codex avec deux délégations, Astra 6.3 medium pour la contre-vérification audio et Luna low pour le contexte. Contrôles EasyEDA repris en série après un conflit de document actif. Résultats retenus après activation explicite de chaque document. Crédits indisponibles.
