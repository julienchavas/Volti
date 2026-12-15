# Volti — Plan d’orchestration matériel et logiciel

Version du 15 décembre 2026 · Catalogue Codex observé sur ce poste

[Suivi des lots et consignes de reprise](SUIVI.md)

L’orchestrateur garde le contexte du produit, arbitre les interfaces, intègre les résultats et rend compte à Julien. Il exécute directement les petits travaux. Il délègue un lot quand un autre modèle peut le traiter avec une consigne courte, ou quand une seconde lecture indépendante réduit un risque précis.

## 1. Choix du modèle

| Responsable | Modèle Codex | Effort initial | Missions |
|---|---|---|---|
| Orchestrateur | Modèle de la session en cours | Selon la décision | Cadrage, choix de conception, arbitrages, coordination Git et restitution. Éviter de doubler le travail du spécialiste. |
| Assistant léger | `gpt-6-luna` | `low` | Extraction ciblée, nomenclature, écarts de références, tri des journaux, mise à jour de CONTEXT.md. Passer à `medium` pour rapprocher plusieurs sources. |
| Réalisation | `gpt-6.2-sol` | `medium` | Scripts EasyEDA, réalisation d’un schéma défini, routage local, firmware, app et intégration. `low` pour une correction mécanique bien délimitée. |
| Relecture visuelle | `gpt-6.1-terra` | `low` ou `medium` | Captures PCB, placement, sérigraphie, vues de façade, ergonomie et écarts de rendu mobile. Faire confirmer chaque cote par géométrie ou plan constructeur. |
| Expertise ponctuelle | `gpt-6.3-astra` | `medium` | Arbitrages à conséquences matérielles, stabilité analogique, concurrence audio, migration persistante et reprise OTA. Si la session traite déjà le problème à ce niveau, réserver le sous-agent à une critique indépendante. |

**Consigne de Julien du 15 décembre 2026.** Pour le raisonnement délégué, utiliser Astra 6.3 en `medium` par défaut, y compris pour la revue indépendante. Passer à `high` uniquement en cas de blocage ou de tentatives répétitives, en précisant la difficulté rencontrée. Conserver les modèles légers pour les tâches d’exécution et de suivi.

Ce choix s’appuie sur les capacités annoncées des modèles disponibles. Les crédits par tâche restent à mesurer. Les noms et les efforts sont des préférences. Vérifier le catalogue au début d’une nouvelle campagne. Si un modèle manque, choisir son équivalent disponible et signaler tout surcoût connu. Les cinq autres modèles observés restent en réserve.

## 2. Règles qui limitent la consommation

1. **Commencer par le coût le plus faible.** Lire `CONTEXT.md`, l’état Git et uniquement les fichiers utiles. Utiliser directement les outils locaux pour calculer, comparer, compiler ou extraire des mesures. Un petit changement de deux ou trois lignes se fait dans la session principale.
2. **Ouvrir zéro ou un sous-agent par défaut.** Un deuxième est utile si ses données et sa mission sont indépendantes. Le plafond de la session est de trois sous-agents simultanés en plus du parent. Réserver la dernière place aux cas justifiés. L’exécution parallèle réduit surtout le délai.
3. **Donner un contexte court.** Utiliser `fork_turns="none"` pour choisir le modèle. Transmettre objectif, chemins, contraintes, preuves attendues et droits d’écriture. Le sous-agent lit les consignes applicables. Éviter les transcriptions complètes, captures redondantes, fichiers CAO bruts dans les messages et journaux entiers.
4. **Réutiliser les résultats.** Une seule extraction par révision des fichiers. Conserver les données détaillées dans un répertoire de travail hors dépôt. Après une modification, invalider seulement les éléments concernés. Réutiliser le même agent pour un complément sur le même lot.
5. **Escalader sur preuve.** En cas d’échec, identifier d’abord la donnée, l’outil ou l’hypothèse en cause. Une reprise ciblée avec un élément nouveau. Si le doute persiste, passer au spécialiste adapté avec le cas minimal. Une mesure physique manquante reste à mesurer. Plafonner l’effort à `high` dans les conditions du §1.
6. **Limiter la revue indépendante.** Un seul lecteur sur le risque principal du lot, après stabilisation du choix et avant engagement coûteux. Lui donner le cahier des charges, la réalisation et les données de référence, en omettant les conclusions du concepteur. L’orchestrateur statue sur les divergences.
7. **Clôturer une seule fois.** Le responsable du lot fournit les fichiers touchés et les observations. Pour plusieurs modifications, Luna met à jour uniquement `CONTEXT.md` conformément à AGENTS.md. L’orchestrateur vérifie le diff, distingue les travaux préexistants, puis crée le commit local ciblé avec le contexte. Push uniquement sur demande.

### Répartition des outils

| Outil | Quand l’utiliser |
|---|---|
| Ponytail | Avant de créer une abstraction, une dépendance ou un outil, rechercher une solution existante et réduire le changement. |
| Elephant–Goldfish | Pour un choix structurant qui mérite une revue contradictoire, par exemple la protection 48 V ou la stratégie OTA. Utiliser une session de revue neuve et le périmètre pertinent du workflow EGM. |
| Graphify | Pour explorer des dépendances transversales du code si un graphe à jour existe. Si la question est locale, une recherche ciblée suffit. Évaluer le coût avant une nouvelle indexation générale. |
| Unslop | Sur un écran ou parcours v2 identifié, avec la charte Volti et des captures comparables. |
| EasyEDA Pro | Netlists Protel2, règles électriques, DRC détaillé, état du cuivre et captures. Suivre le [guide du poste](../hardware/EASYEDA_CLI_GUIDE.md). |

## 3. Campagne matérielle V2.2

Le rapport de revue du 15 décembre porte sur la base `7a041e9`. Relever les changements depuis cette base, y compris les fichiers locaux. Les nouvelles observations priment sur les captures antérieures. L’objectif de cette campagne est de corriger les quatre cartes V2. La V1 est une référence historique. Toute intervention sur `hardware/Volti/sch/Schematic1/Alimentation.esch2` exige une validation explicite.

**Exclusivité EasyEDA.** Une seule personne ou un seul agent écrit dans le projet à la fois, même sur des cartes distinctes. Les documents partagent le manifeste. Si la GUI utilise le projet, travailler sur une copie de l’état enregistré pour l’analyse. Vérifier les changements concurrents avant intégration. Fermer uniquement les sessions créées pour le lot.

| Ordre | Lot et décision | Délégation recommandée | Critère de sortie |
|---|---|---|---|
| H0 | État de départ et interfaces | Parent et CLI. Luna si la BOM a changé | Identifier révision, schémas, netlists, règles, alertes existantes, brochages des faisceaux et écarts locaux. |
| H1 | Core, cible proposée 6–60 V, protection, appel de courant, veille, alimentation USB et LED | Parent pour les hypothèses, Astra pour le risque électrique, Sol pour l’édition validée | Budget de tension et de courant par état, marges de protection, pertes et démarrage calculés. Définir les essais thermiques et de transitoires. |
| H2 | Core, choix du module et interfaces | Sol pour croiser GPIO, RAM, flash et firmware. Parent pour l’arbitrage AAC | Variante d’ESP32, antenne, brochages, détrompages et comportement au reset établis avant placement. |
| H3 | Audio, isolation P48, réception XLR et mélange, niveaux, sortie L/HF | Astra sur le calcul analogique si nécessaire, Sol pour l’édition | Vérifier les prises libres et occupées, les gains, le mode commun, les charges et les défauts. Définir la fonction de la sortie XLR. |
| H4 | DMX et Pots | Sol, deux passages successifs. Luna pour les références alternatives | Découplage et état au repos du DMX, isolation, loi et course des potentiomètres, fonctionnement sans extension. |
| H5 | Implantation et routage des cartes | Sol pilote EasyEDA. Terra relit les vues ciblées après placement | Confirmer encombrements et façade avant routage. Contrôler cuivre de puissance, retours, I²S, USB, vias dans les pastilles, fixations et sérigraphie. |
| H6 | Coût et dossier de fabrication | Outils locaux et Luna. Parent pour le choix final | Comparer les devis à quantité égale, composants, assemblage, faisceaux et outillage inclus. Refaire le contrôle électrique de toute substitution. |
| H7 | Qualification physique | Parent et opérateur du banc. Luna résume les mesures | Résultats traçables par carte, charge et configuration. Distinguer une validation CAO d’une validation au banc. |

**[Bilan H0 et étude H1](H0_H1.md).** H0 terminé sur copie. H1 à finaliser avant édition CAO. Rechercher d’abord les caractéristiques de la source, du câble, de l’ampli (courant, capacité d’entrée, MUTE/EN) et du ruban. Si elles manquent, présenter les limites par scénario avant de figer les références. Pendant ce relevé, une seule analyse indépendante en lecture seule peut préparer les calculs Audio. Traiter les modifications partagées séquentiellement.

**À chaque lot CAO.** Conserver la liste des changements de nets attendus. Attendre la cohérence de l’éditeur pour le contrôle schéma et la netlist, puis la persistance avant lecture du disque. Comparer les groupes de broches, reconstruire les plans concernés sur la copie de travail et examiner DRC, connexions restantes, format et rendu. Documenter les avertissements résiduels. Avant fabrication, contrôler aussi Gerbers, perçages, pochoir, BOM, placement et façade.

## 4. Campagne logicielle

Respecter la répartition des dossiers définie dans [CONTEXT.md, §0](../CONTEXT.md). Les profils ci-dessous s’appliquent aux lots confiés à Codex. Coordonner la passation avec les responsables actifs avant écriture. L’application maintenue est `webapp-v2/`. La v1 reste gelée.

| Tâche | Premier choix | Quand renforcer la revue | Résultat attendu |
|---|---|---|---|
| Configuration des cartes et alimentation | Sol, medium | Astra si risque de démarrage, d’activation intempestive ou de coupure pendant une écriture | Matrice V1/V2, compatibilité esp32 et esp32s31, GPIO, USB seul, maintien et coupure ampli. |
| ES8388, filtres, gains et calibration | Sol, medium | Astra pour instabilité numérique, saturation, protection des voies ou erreur de phase | Gain par source, crêtes, réponse fréquentielle, comportement en bypass et au changement de profil. |
| A2DP, AVRCP, I²S, DSP temps réel | Sol pour isoler le cas et mesurer | Astra si blocage entre tâches, perte audio persistante ou arbitrage RAM/latence | Reproduction, cause et mesures avant/après de tas minimal, délais, débordements et lecture simultanée BLE. Tester le repli sans PSRAM. |
| BLE, paramètres et profils | Sol, medium, contrat défini par le parent | Astra si migration NVS ou rupture de compatibilité | Contrat §0.1, commandes et réponses, anciennes versions, profils synchronisés. Mesurer `ParameterManager::toJson()` en octets, valeurs extrêmes comprises. Limite 514 à MTU 517, viser 509 à MTU 512. Signaler tout dépassement. |
| LED, DMX et potentiomètres | Sol, low ou medium | Revue électrique si le courant ou le brochage change | Limites de puissance, état au boot, comportement sans extension et correspondance des commandes. |
| PWA et Android | Sol pour la logique, Terra sur les écrans modifiés | Revue croisée si le contrat BLE, le micro ou la reconnexion changent | Démo et appareil réel distingués, parcours d’erreur, compatibilité des versions. Pour une compilation APK, vérifier la copie versionnée dans APK/. |
| OTA et persistance | Parent et Astra pour le schéma de reprise, puis Sol | Relecture indépendante avant changement de partitions ou déploiement | Contrat [OTA](OTA.md), taille des images, interruption, retour arrière, état NVS et identité série préservés. |
| Documentation et résultats | Luna, low | Parent si les sources se contredisent | Faits observés, commandes utiles, limites et prochain travail. |

Pour une évolution BLE, convenir d’abord des formats et cas d’erreur. Confier ensuite firmware et app à leurs responsables respectifs. Les deux peuvent avancer en parallèle après accord sur le contrat. Une seule intégration de bout en bout clôt le lot. Pour les compilations, isoler les configurations des cibles et vérifier la révision réellement compilée. Distinguer compilation, flash et comportement observé.

## 5. Consigne et suivi des crédits

**Exemple de mission courte pour Sol, lot H4**

> Examiner uniquement la carte DMX sur la copie indiquée. Comparer les broches 1/2, 7/8, 14/15 et 16/15 avec la fiche CA-IS3098VW. Fournir les valeurs présentes, distances, écarts et trois corrections prioritaires. Lecture seule. Ne pas ouvrir de deuxième session sur le projet partagé. Réponse de 200 mots maximum, avec référence des mesures.

Pour une mission d’écriture, ajouter les fichiers autorisés, interfaces à préserver et critères de réussite. Le sous-agent remet le diff et les preuves au parent. Il signale les incertitudes et s’arrête quand le résultat demandé est obtenu. Le parent garde la décision de commit et la responsabilité des opérations sur matériel.

| Exemple de demande | Budget de départ en délégations métier |
|---|---|
| Lire une valeur, retrouver un GPIO, expliquer une alerte | 0, outil local et réponse directe |
| Mettre à jour un groupe de références ou corriger une fonction isolée | 1, Luna pour les données ou Sol pour le code |
| Refaire un étage analogique sensible | 1 expertise ciblée, puis 1 réalisation après décision |
| Modifier un écran | 1 réalisation, puis 1 revue visuelle si le rendu le justifie |
| Corriger une coupure audio intermittente | 1 diagnostic Sol, puis Astra uniquement si la cause reste ambiguë |

La mise à jour légère de CONTEXT.md prévue dans AGENTS.md est comptée séparément. Ces budgets portent sur les appels prévus. La facturation dépend de l’usage réel.

**Mesure en fin de lot.** Dans le compte rendu, noter le lot, les modèles et efforts utilisés, le nombre de délégations, les reprises, le résultat accepté et les crédits observés si le compteur les expose. Si le compteur est global, préciser les éventuelles activités concurrentes. Indiquer « indisponible » dès que l’attribution est incertaine. Ne pas convertir arbitrairement des tokens en crédits.

Après trois lots comparables, examiner le coût par lot accepté, reprises incluses. Si Luna nécessite des corrections régulières sur une famille de tâches, la confier directement à Sol. Si une mesure est répétitive, privilégier sa collecte automatique. Garder les expertises coûteuses pour les décisions qui changent la conception ou la fiabilité du produit.
