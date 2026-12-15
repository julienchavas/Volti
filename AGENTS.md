# Règles de travail du dépôt (`A2DP-DSP` / Volti)

## 1. Reprise & suivi systématique (`CONTEXT.md`)
- **En début de session** : toujours lire `CONTEXT.md` à la racine du dépôt avant de modifier du code, des schémas ou de la documentation.
- **Avant de terminer une tâche** (dès qu'un fichier du dépôt est modifié ou qu'un jalon matériel/build/flash évolue) :
  1. Mettre à jour `CONTEXT.md` (date, faits marquants, état build/tests/flash, liste TODO, pièges découverts).
  2. Garder `CONTEXT.md` **concis (< 200 lignes)** et factuel (ne noter que ce qui a réellement été observé, compilé ou testé).
  3. Inclure `CONTEXT.md` dans le commit Git de travail (sauf instruction contraire de l'utilisateur).

## 2. Optimisation des tokens (délégation à un sous-agent léger)
- Pour les lots Volti, appliquer le [plan d’orchestration](docs/ORCHESTRATION.md). Choisir le modèle selon le risque, privilégier les outils locaux pour les mesures et respecter les responsables de `CONTEXT.md` §0. Sous Codex, déléguer les tâches prévues par ce plan quand cela réduit le travail ou apporte une revue indépendante.
- Lorsqu'une tâche comporte plusieurs modifications, déléguer la mise à jour de `CONTEXT.md` à un **sous-agent léger/économique** (selon l'outil/poste : modèle `flash_lite` / `flash` ou **Claude Haiku**) en lui transmettant uniquement la liste exacte des fichiers modifiés et des résultats de tests/builds observés.
- Pour un simple ajustement de 2–3 lignes, mettre à jour `CONTEXT.md` directement par édition ciblée.

## 3. Discipline Git
- Ne jamais commiter `build/`, `sdkconfig`, `managed_components/`, ni de fichiers incomplets/non demandés (en particulier `webapp/` tant que ses fichiers sont vides).
- Ne jamais exécuter `git push` sans demande explicite de l'utilisateur.

## 4. Invariants techniques & langue
- Répondre à l'utilisateur en **français**, de façon concise.
- Préserver la compatibilité `esp32` et `esp32s31` dans `main/board_config.h` et `main/audio/`.
- Vérifier que `ParameterManager::toJson()` reste dans le budget BLE (`<= 514` octets avec MTU `517`).
- Ne pas modifier `hardware/Volti/sch/Schematic1/Alimentation.esch2` sans validation explicite de l'utilisateur.
