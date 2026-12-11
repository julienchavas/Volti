# Guide CLI & Contrôle IA EasyEDA Pro (`v4.1.128`)

Référence opérationnelle locale pour piloter **EasyEDA Pro** depuis un agent (headless, captures visuelles, DRC/ERC, routage, exports JLCPCB) sans corrompre la synchro `.eprj3`.

> **Règle de coordination multi-agents** : ne jamais ouvrir de session EasyEDA Pro sur `hardware/Volti/Volti.eprj3` ni modifier `hardware/Volti/` tant qu'un autre agent (ou la GUI) y travaille.

---

## 1. Invocation sur ce poste Linux (Antigravity)

Deux pièges locaux à respecter systématiquement :
1. **Variable `ELECTRON_RUN_AS_NODE=1`** : Antigravity exporte `ELECTRON_RUN_AS_NODE=1` dans le shell, ce qui fait démarrer le binaire comme Node.js au lieu d'EasyEDA Pro. Toujours lancer avec `env -u ELECTRON_RUN_AS_NODE`.
2. **Ordre des flags Electron** : le wrapper `~/.local/bin/easyeda-pro` place `--no-sandbox --gtk-version=3` *avant* `"$@"`, ce qui fait rejeter `--no-sandbox` par le parseur CLI (`Unknown command: --no-sandbox`). Toujours appeler directement le binaire avec les flags Electron **à la fin** :

```bash
EDA="env -u ELECTRON_RUN_AS_NODE /home/jch/.local/opt/easyeda-pro/easyeda-pro"
FLAGS="--no-sandbox --gtk-version=3"

$EDA doctor $FLAGS
$EDA session list $FLAGS
```

### Sous Windows (`2026-12-11`)

- Binaire : `C:\Program Files (x86)\easyeda-pro\easyeda-pro.exe`. Pas de flags Electron.
- Récupérer la sortie avec `Start-Process -Wait -NoNewWindow -RedirectStandardOutput <fichier>`.
- `--args '<json>'` passe mal par PowerShell. Il vaut mieux injecter les arguments en tête du fichier JS : remplacer `__CLI__.args` par une constante `const __ARGS = {...};` dans une copie du script.
- Juste après `open --headless`, `getAllPcbsInfo()` peut renvoyer `undefined` : attendre environ 8 s avant le premier appel.

### Sécurité `.eprj3` & sessions
- Les projets dossier `.eprj3` sont en **synchro bidirectionnelle** avec l'éditeur : une édition disque recharge l'éditeur, une sauvegarde éditeur écrase le disque.
- Toujours fermer la GUI avant toute écriture disque directe sur `.esch2`/`.epcb2`.
- Toujours fermer les sessions headless créées par CLI en fin de tâche :
  ```bash
  $EDA session close --session <id> --destroy $FLAGS
  # En dernier recours (fenêtre bloquée) :
  $EDA session abort --session <id> $FLAGS
  ```

---

## 2. Commandes CLI officielles (`EasyEDA Pro 4.1.128`)

| Commande | Rôle |
| :-- | :-- |
| `open [--path <eprj3>] [--headless true]` | Ouvre un projet (ou éditeur nu) et retourne son `session` id |
| `doctor` | Vérifie la connexion au serveur/client local EasyEDA Pro |
| `session list \| close \| abort` | Liste, ferme (`--destroy` pour détruire la fenêtre) ou tue une session |
| `mode query \| switch` | Lit ou bascule le mode global (`offline` / `half_offline`) |
| `invoke --session <id> --code-file <js> [--args '<json>'] [--timeout <ms>]` | Exécute une fonction async dans l'espace de commande de l'éditeur (`--code` limité ~32 Ko → préférer `--code-file`) |
| `functions` | Liste les extensions enregistrées dans la session |
| `doc api [--class-name <C>] [--method-name <M>] [--search <kw>]` | Découvre dynamiquement l'API statique `eda.*` (classes, interfaces, enums) |
| `doc external` / `doc format` | API injectées par extensions (`external.*`) / format `.eprj3` |
| `format validate --file <path> [--fail-on-problem] [--lenient]` | Valide un fichier `.esch2`/`.epcb2`/`.epan2` (structure, JSON, en-têtes, références croisées) |
| `--mcp stdio \| http --port 3030` | Démarre le serveur MCP intégré |

> **Piège `invoke`** : `ok: true` dans l'enveloppe CLI signifie uniquement que le script JS s'est exécuté sans exception — **pas** que l'opération métier a réussi. Toujours vérifier les retours dans le JS et lever (`throw new Error(...)`) en cas d'échec.

---

## 3. API `eda.*` clé (conception, captures, DRC, routage, fabrication)

La quasi-totalité des méthodes `eda.*` sont **asynchrones** (`await`).

### Navigation & synchronisation document
- Lister les pages / PCB :
  - `await eda.dmt_Schematic.getAllSchematicPagesInfo()`
  - `await eda.dmt_Pcb.getAllPcbsInfo()`
- Ouvrir & activer avant toute lecture de graphe/netlist/DRC :
  - `const tabId = await eda.dmt_EditorControl.openDocument(uuid)`
  - `await eda.dmt_EditorControl.waitForDocumentReady(...)`
  - Après écriture via API `Source*` (asynchrone sur disque) : `await eda.sch_Document.waitForAllDocsConsistent()` avant de relire ou lancer la DRC.

### Boucle d'inspection visuelle par capture d'écran
Permet à l'agent de voir réellement le schéma ou le PCB rendu par EasyEDA Pro (et d'itérer avec `read_file` sur le PNG généré) :
1. Cadrer tout le document :
   `await eda.dmt_EditorControl.zoomToAllPrimitives(tabId)`
2. Capturer la vue courante (`Blob` PNG) et l'écrire sur disque :
   `const imgBlob = await eda.dmt_EditorControl.getCurrentRenderedAreaImage(tabId)`
   (convertir `await imgBlob.arrayBuffer()` en `Uint8Array` / fichier `.png` via l'API fichier ou retour base64 vers le script appelant, puis inspecter l'image).
3. Rendu 3D (si disponible dans la session) :
   `await eda.pcb_RayTracerEngine.exportImage(...)`

### Vérifications natives (Format, ERC/DRC Schéma, DRC PCB)
- **Format texte `.esch2`/`.epcb2`** : `easyeda-pro format validate --file <fichier> --fail-on-problem $FLAGS`
- **DRC Schéma** : `await eda.sch_Drc.check(strict, true, false)`
  - Avec `includeVerboseError = false`, les `warn` font aussi retourner `false`. Passer `true` pour recevoir `ISCH_DrcError[]` et filtrer sur `type` (`'fatalError'` / `'error'` / `'warn'`).
- **DRC PCB détaillée** : `await eda.pcb_Drc.checkDetailed({ includeGroups: true })`
  - Lève `INCOMPLETE_RESULT` si une règle échoue à s'exécuter (ne jamais considérer comme un succès).

### Synchro Schéma → PCB, Cuivre & Autorouteur
- **Importer les changements du schéma en headless** :
  `await eda.pcb_Document.importChanges(schUuid, true)` (`force = true` obligatoire en headless pour ne pas bloquer sur la boîte de confirmation, puis relire composants/netlist pour confirmer).
- **Reconstruire les plans de cuivre** :
  `await eda.pcb_PrimitivePour.rebuildAllCopperRegions()` (ou `rebuildCopperRegionsByLayer(...)`).
- **Autorouteur** :
  - Export/import : `eda.pcb_ManufactureData.getAutoRouteJsonFile(...)`, `eda.pcb_Document.importAutoRouteJsonFile(...)` / `importAutoRouteSesFile(...)`.
  - **Piège terrain Volti (`ULTRA_FAST`)** : l'autorouteur `ULTRA_FAST` lit mal les pastilles traversantes `ELLIPSE` (largeur en mm) de certaines empreintes JLC ainsi que les trous de fixation M3 → placer des *fills* temporaires au net du pad avant de lancer le routage, puis nettoyer/reconstruire les plans.

### Sauvegarde & Exports fabrication (JLCPCB)
- Sauvegarde : `await eda.sch_Document.save()`, `await eda.pcb_Document.save()`.
- Exports `eda.pcb_ManufactureData` :
  - `getGerberFile(...)` (Gerbers + perçage)
  - `getPickAndPlaceFile(...)` (CPL)
  - `getBomTemplateFile(...)` (BOM)
  - `getPdfFile(...)` (PDF schéma/PCB)

---

## 4. Workflow itératif recommandé (reprise hardware)

1. **Contrôle santé** : `$EDA doctor $FLAGS` puis `$EDA session list $FLAGS` (s'assurer qu'aucune session GUI concurrente n'est ouverte).
2. **Ouverture headless** : `SID=$($EDA open --path hardware/Volti/Volti.eprj3 --headless true $FLAGS)` (extraire le `session` id JSON).
3. **Découverte API** : si un nom de méthode ou enum manque, interroger `$EDA doc api --class-name <Classe> $FLAGS` avant d'écrire le script JS.
4. **Exécution ciblée (`invoke --code-file`)** :
   - Ouvrir la page cible (`openDocument` + `waitForDocumentReady`).
   - Appliquer les modifications (schéma : préférer les fils directs aux netports quand c'est lisible, marquer explicitement les broches NC, éviter tout composant isolé).
   - Valider le résultat métier dans le script avant de retourner.
5. **Boucle visuelle + DRC** :
   - `zoomToAllPrimitives` → `getCurrentRenderedAreaImage` → inspection visuelle du PNG.
   - `sch_Drc.check` / `pcb_Drc.checkDetailed` jusqu'à **0 erreur fatale/DRC**.
6. **Sauvegarde & fermeture** : `save()` → `session close --session $SID --destroy` → `format validate` sur les fichiers modifiés avant commit Git.

---

## 5. Ressources officielles

- Documentation CLI EasyEDA Pro : https://prodocs.easyeda.com/en/api/guide/cli.html
- Guide CLI pour agents IA (`cli-for-ai.md`) : https://prodocs.lceda.cn/storage/texts/api/guide/cli-for-ai.md
- Dépôt d'exemple & workflow agent (`using-easyeda-cli-to-design-pcb-with-ai`) : https://github.com/easyeda/using-easyeda-cli-to-design-pcb-with-ai#en-install-agent
- Vidéo de démonstration : https://www.youtube.com/watch?v=gIxV_c5oGOo
