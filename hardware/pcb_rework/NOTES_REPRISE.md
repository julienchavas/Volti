# Refonte PCB `PCB_Volti_Core`: note de reprise (Claude, 2026-12-11)

> **État : TERMINÉ (2026-12-11, poste Windows).** Le PCB final est dans `hardware/Volti/pcb/PCB_Volti_Core.epcb2` : DRC 0 (`includeGroups:true`), 1483 pistes, 271 vias dont 115 de couture, plans GND et îlot AGND. Rendus : `renders/final_easyeda.png` et `renders/final_copper.png`.
>
> Ce qui a été fait depuis la TODO du §7 :
>
> - **`I2S_DIN`** : la pastille du codec était enfermée par `I2S_WS`/`I2S_DOUT`. Elle est routée avec `tools/mroute.py`, un routeur maison A* sur 2 couches : sortie sous l'ESP32 en Bottom, puis diagonale en Top au sud de `WS`, le long de la frontière AGND. Le polygone AGND passe donc à **y 18,85** entre x 67,6 et 69,0 (au lieu de 19,15).
> - **`5V_SYS` → `U6`** : longe le bord nord, passe sous l'USB-C en Bottom, puis rejoint `C_A3V3_IN` en diagonale.
> - **Écarts corrigés** :
>   - arrivées `5V_USB`/GND de l'USB-C, qui passaient sur les 2 trous de centrage NPTH en (43,10 ; 39,2) et (48,90 ; 39,2) ;
>   - `5V_SYS` affinée à 0,6 mm le long du fill `5V_BUCK` ;
>   - `C_BULK` décalé de +0,1 mm (bord de carte) ;
>   - pistes de liaison entre les 9 sous-pastilles du pad 39 de l'ESP32.
> - **Objets temporaires** : `TMP_*`, fills temporaires et `AUTO_GND_L2` supprimés.
> - **Plans** : pours GND (carte entière) et AGND (îlot), en Top et Bottom. Enregistrements `POURED` orphelins retirés du fichier.
> - **Sérigraphie** : titres 3V3, PROTECTION, AMP SWITCH, AUDIO A3V3, CODEC et VOLTI CORE V2.1. Il n'y avait pas de place libre pour les autres.
>
> Le reste de la note décrit le chemin suivi. Il n'est utile que pour une nouvelle reprise.

> **Pour Claude, sur un autre poste.** Lis cette note en entier avant de toucher au PCB. Lis aussi `AGENTS.md`, `CONTEXT.md` et `hardware/EASYEDA_CLI_GUIDE.md`.

## 1. Demande utilisateur (à respecter)

On repart de zéro sur l'implémentation PCB de la carte principale. L'utilisateur trouvait le rendu précédent mauvais : beaucoup de croisements inutiles.

- Format **paysage**, idéalement 85 × 40 mm, **100 × 50 mm maximum**.
- **Connecteurs sur les bords.**
- **Étages d'alimentation lisibles.**
- **Partie analogique distincte**, soin des perturbations de proximité, meilleure qualité audio possible.
- Utiliser `hardware/EASYEDA_CLI_GUIDE.md`.
- Effort "extra high" jugé pertinent : **aller jusqu'au bout** (DRC 0, vérifs, commit).

Choix fait : **90 × 45 mm**, 2 couches, composants face Top, rayon d'angle 2 mm, 4 × M3 NPTH à 3,8 mm des bords.

Pourquoi pas 85 × 40 : la surface des empreintes avec leur zone de courtoisie fait 1822 mm², soit 56 % de 85 × 40. C'est trop dense en 2 couches simple face si on veut un plan de masse correct. La bande vide entre l'ESP32 et le codec, environ 8 mm, sert de couloir I2S/I2C et de « fossé » numérique/analogique.

**Rien n'a été modifié** au schéma, au netlist ni aux GPIO (pas de swap de broches, le firmware `board_config.h` REV2 est inchangé).

## 2. Où est le travail

| Chemin | Contenu |
|---|---|
| `wip/PCB_Volti_Core.epcb2` | PCB en cours, issu de la copie de travail headless. **Pas encore copié** dans `hardware/Volti/pcb/` |
| `wip/Volti.eprj3` | `.eprj3` de la copie de travail (pour info) |
| `tools/` | Tous les scripts (Python + JS `invoke`) et les données de placement/routage |
| `renders/` | `placement.png` (placement final), `analog_hand.png` (routage manuel analogique), `board_route3.png` (état après 3ᵉ autoroutage) |

État de `hardware/Volti/` au moment du push :

- `Volti.eprj3` et `pcb/PCB_Volti_Core.epcb2` étaient modifiés par la **GUI de l'utilisateur**, restée ouverte : composants dispersés, pas de contour. Ces modifications n'ont **pas** été commitées.
- `PCB_Volti_Core_BACKUP.epcb2` et `hardware/Volti_backup/` appartiennent à l'utilisateur et ne sont pas commités.
- Dans le dépôt, `hardware/Volti/pcb/PCB_Volti_Core.epcb2` reste donc l'**ancienne version routée** (92 × 46).

## 3. Reprendre sur un nouveau poste

1. `git pull`.
2. Re-cibler les chemins absolus des outils :
   ```bash
   grep -rl /home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools hardware/pcb_rework/tools | xargs sed -i "s#/home/jch/Documents/JCH/A2DP-DSP/hardware/pcb_rework/tools#$PWD/hardware/pcb_rework/tools#g"
   ```
   Changer aussi le chemin du binaire EasyEDA dans `tools/inv.sh` si besoin.
3. Préparer une copie de travail hors dépôt, dans le scratchpad, **jamais dans `hardware/Volti` tant qu'une GUI est ouverte** :
   ```bash
   W=<scratch>/work; mkdir -p $W && cp -r hardware/Volti $W/ && rm -f $W/Volti/pcb/PCB_Volti_Core_BACKUP.epcb2
   cp hardware/pcb_rework/wip/PCB_Volti_Core.epcb2 $W/Volti/pcb/PCB_Volti_Core.epcb2
   $EDA open --path $W/Volti/Volti.eprj3 --headless true $FLAGS   # noter le sessionId
   echo <sessionId> > hardware/pcb_rework/tools/SESSION
   ```
4. Vérifier que le WIP est bien chargé :
   ```bash
   tools/inv.sh tools/dumpcu.js '{"out":"…/cu.json"}'
   python3 tools/rcu.py cu.json r.png
   ```
   On doit obtenir environ 1450 lignes, 151 vias et 1 pour `AUTO_GND_L2`.
   - **Si le `.epcb2` copié n'est pas pris en compte** (synchro `.eprj3`), le reconstruire à partir des scripts, voir §6.
5. Continuer la TODO du §7.

## 4. Placement (`tools/pl.py`, unités mm, Y vers le haut, origine coin bas-gauche)

Conversion EasyEDA : `x_mil = x/0.0254`, `y_mil = (y − 45)/0.0254`. Le coin haut-gauche est en (0, 0) dans EasyEDA.

- **Zone PUISSANCE (x 0–31)** :
  - Bord ouest : `J_PWR_IN` en haut, `J_AMP_OUT` en bas, `C_BULK` entre les deux.
  - Colonne TO-252 : `F1` → `Q_RP` (tab au nord) / `Q_AMP` (tab au sud). Le nœud `VIN_PROT` est une bande horizontale entre les deux.
  - Buck 5 V (`U4` à (23,6 ; 31,3)) :
    - `C_IN_HF` collé sous VIN/PGND ;
    - pile `C_IN1`/`C_IN2` en dessous ;
    - `L1` au nord, `C_BUCK2`/`C_BUCK1` à l'est de `L1`, `D_OR1` au nord.
  - Réseau EN/soft-latch à l'est (orientations retournées : `BUCK_EN` côté est). `Q_EN` est en rot 90.
  - Driver de grille `Q_AMP` sous la bande.
  - LED (`J_LED`, `U7` rot 0, `R_LED`, `C_LED_LS`) au bord sud. Le courant LED reste dans la zone puissance.
  - `J_PWR_BTN` au bord sud. `U5` (LDO 3V3) à la frontière puissance/numérique.
- **Zone NUMÉRIQUE (x 31–63)** :
  - `U1` ESP32 rot 90 à (46 ; 20,4).
  - USB-C au bord nord (46 ; 40,45 ; rot 180).
  - `U8` CP2102, `U_ESD` en flux traversant, diodes OR 5 V (`D_OR1`/`D_OR2`) au nord-ouest.
  - Boot/reset, `R_MCLK`, pull-ups I2C au nord-est.
  - `J_CTRL` et `J_DMX` au bord sud.
- **Zone ANALOGIQUE (x ≥ 63, AGND)** :
  - `U35` ES8388 rot 270 à (70,4 ; 21,4). Broches numériques à l'ouest et nord-ouest, analogiques à l'est et au sud.
  - `J_AUDIO_IN` au bord est, `J_AUDIO_OUT` au bord sud, LDO `U6` (A3V3) au nord-est, rot 180.
  - Condensateurs orientés pastille signal vers le codec : VMID et ADCVREF au nord-est, AVDD sur une ligne y 20,7 avec `FB_A3V3`, sorties au sud.
  - `R_GND_TIE` (0 Ω) à cheval sur la séparation GND/AGND, au sud-ouest du codec.

Outils de placement :

- `render.py`/`run_render.py` : rendu et chevauchements.
- `legal.py` : légaliseur.
- `zoom.py` : zoom avec noms de nets.
- `crop.py` : recadrage.

La géométrie (`geom.py` + `parts.json`) a été vérifiée contre EasyEDA : écart < 0,05 mm sur toutes les pastilles.

## 5. Cuivre déjà posé dans le WIP

Le cuivre posé à la main est **verrouillé** (`primitiveLock = true`). Ce qui est sorti de l'autorouteur ne l'est pas.

### `tools/hand.py` : zone analogique, posée à la main

Toutes les liaisons analogiques sont faites, en couche Top :

- IN_L/IN_R → `C_IN` → LIN1/RIN1 ;
- LOUT1/ROUT1 → `C_OUT` → OUT_L/OUT_R vers `J_AUDIO_IN.5/6` et `J_AUDIO_OUT` ;
- `R_BLD` ;
- VMID, ADCVREF, AVDD, VREF ;
- DVDD vers `C_DV1`/`C_DV2`/`FB_D3V3`.

Trois passages en Bottom sont volontaires :

- **OUT_L** : de la pastille TH `J_AUDIO_IN.5` à la pastille TH `J_AUDIO_OUT.1`, sans via. C'est le seul croisement L/R inévitable, prouvé par l'ordre des broches sur le pourtour.
- **A3V3** : de la pastille TH `J_AUDIO_IN.1` au via (84,6 ; 21,6), sous les voies d'entrée.

Vias AGND :

- 4 dans l'EP du codec ;
- un à côté de chaque pastille AGND de condensateur.

Côté GND : `R_CE` et sa sortie GND, broche GND 4 du codec → `C_DV`, via GND (64,85 ; 22,9).

Amorce 5V_SYS jusqu'à (66,0 ; 33,6).

Les amorces numériques du codec (I2S, I2C, MCLK) ont été **retirées**, marquées `# removed` dans `hand.py`. L'autorouteur les fait.

### `tools/power.py` : puissance, posée à la main

- `VIN_RAW` 1,8 mm, `VIN_FUSE` 1,6 mm.
- **Fill `VIN_PROT`** : bande `C_BULK`–`Q_RP.S`–`Q_AMP.S`–`DZ_RP`–`R_GS`/`R_BE`/`Q_EN`–pile `C_IN`.
- Piste TVS, `AMP_VOUT` 2,2 mm.
- `BUCK_SW`, `BOOT`, `VCC`, fill `5V_BUCK` (`L1` → `C_BUCK` → `D_OR1`) + piste de mesure vers `R_FBT`.
- Liaison 5V_SYS `D_OR1`–`D_OR2`.
- Vias GND : `U4` EP (6), `C_IN`, `C_BUCK`, `C_VCC`, `C_BULK`, TVS, `R_RP`, et 4 vias autour du pad 39 de l'ESP32.

### Contrôle local

`tools/ldrc.py` contrôle garde, connectivité et fills (hachurés) : 0 erreur à 0,15 mm.

### Autorouteur `ULTRA_FAST` (`route.js`, config dans `tools/route_args.json`)

3ᵉ passage : 1447 segments, 113 vias, 0 violation.

Restent ouverts :

- `5V_SYS`(2) ;
- `I2S_DIN`(2), pastille scellée par la zone interdite (bord à y 18,9) ;
- `GND`(8) : pad 39 ESP32 et pastilles GND enfermées, à traiter par les plans de masse.

### Objets temporaires présents dans le WIP

**À supprimer** avant les plans et la DRC.

- Fills temporaires sur toutes les pastilles TH rondes (contournement du piège ELLIPSE). Ids dans `tools/tmp_ids.json` → `fills`.
- Régions `NO_WIRES` :
  - `TMP_M3_0..3` (ids dans `tmp_ids.json` → `regions[0..3]`) ;
  - `TMP_ESP_TOP` : Top, sous le module ESP32 ;
  - `TMP_PWR_BOT` : Bottom, zone puissance x < 18 ;
  - `TMP_ANALOG` : polygone x ≥ 69,75 et y < 18,9 pour x ≥ 65,8.

  Les ids de `TMP_ESP_TOP`/`TMP_PWR_BOT` sont dans `tmp_ids2.json`, celui de `TMP_ANALOG` dans `tmp_ids3.json`.

  > Si les ids ne correspondent plus après rechargement, supprimer par nom de région (`getState_RegionName()` commence par `TMP_`). Pour les fills temporaires : ce sont **tous les fills non verrouillés**, les 2 fills de puissance étant verrouillés.
- Pour `AUTO_GND_L2` : supprimer et refaire (voir §7). `format validate` signale 8 `REF_DANGLING` « POURED parent introuvable », restes de pours supprimés. Ils disparaissent au `rebuildAllCopperRegions`. Les 13 `SCHEMA_REQUIRED` snapXSize existaient déjà dans HEAD.

## 6. Scripts (`tools/`)

Usage : `inv.sh <fichier.js> '<args json>'`. Variables d'environnement : `TMO` (ms), `HC` (taille de la sortie). Le fichier `SESSION` contient l'id de session headless.

| Script | Rôle |
|---|---|
| `apply.js` | Efface tout le routage, crée le contour 90 × 45 r2, déplace les 4 M3 et les 100 composants (`apply_args.json`) |
| `move.js` | Re-synchronise les positions des composants depuis `pl.py` (`mv_args.json`) |
| `mk_hand.js` / `mk_power.js` | Créent le cuivre manuel verrouillé : `hand_args.json`, `pw_args.json`, générés depuis `hand.py`/`power.py`, voir l'historique de génération dans la note |
| `tmp.js` | Crée les fills et régions temporaires (`tmp*_args.json`) |
| `clean.js` | `{"fills":[…],"regions":[…],"engine":true}` : supprime ces objets et, si `engine`, tout le cuivre **non verrouillé** et les pours |
| `delnet.js` | Supprime lignes et vias d'une liste de nets |
| `route.js` | `startAutoRouting` ULTRA_FAST + attente de fin + journal |
| `dump.js`, `dumpcu.js` | Exports |
| `rcu.py` | Rendu du cuivre (plein ou zoom) |

**Reconstruction depuis zéro**, si le WIP ne se recharge pas :

1. `apply.js` ;
2. `mk_hand.js` (après `hand.py`) puis `mk_power.js` ;
3. `tmp.js` ×3 ;
4. `route.js`.

Générer les arguments ainsi :
```python
json.dump({'T':hand.T,'V':hand.V,'H':45}, …)
json.dump({'T':power.T,'V':power.V,'F':power.F,'H':45}, …)
```

### Pièges découverts (à garder)

- `pcb_MathPolygon.createPolygon([x,y,'L',…])` doit être **fermé** : répéter le 1er point. Sinon `Fill.create`/`Region.create` échouent ("reading 'primitiveId'"). `'R'` et `'CIRCLE'` fonctionnent tels quels.
- L'autorouteur ULTRA_FAST **ne compte pas le cuivre existant comme connexion**. Il vise toujours la pastille :
  - les amorces manuelles ne lui servent à rien ;
  - une pastille dans une zone `NO_WIRES` est rapportée « sealed ».

  Il faut donc soit laisser la pastille accessible, soit router entièrement à la main. Le cuivre existant reste un obstacle respecté (0 violation).
- `pours:[{layer:2,net:'GND'}]` + `ground:{pattern:'GND'}` fait poser des vias de descente GND par l'autorouteur et crée `AUTO_GND_L2` sur toute la carte. Ce pour couvre aussi la zone AGND : il **faut le remplacer** par les pours découpés.
- Sous le module ESP32, la Top est interdite. Le Bottom sert de « tunnel » pour les signaux lents.

## 7. TODO restante, dans l'ordre

1. **Codec `I2S_DIN`** : abaisser le bord de `TMP_ANALOG` à environ y 18,8 et relancer, ou router `DIN` à la main **jusqu'à la broche de l'ESP32** (`U1.7` en (44,86 ; 11,9)).
2. **`5V_SYS` vers U6** : l'autorouteur passe un tronc dans le couloir ESP32 ↔ codec, qui croise les I2S. Vérifier visuellement. Si c'est moche, router le tronc à la main (Top) et faire sauter les I2S dessous, ou l'inverse.
3. Relire visuellement tout le routage. Rendu `rcu.py` puis zooms :
   - éviter les pistes en Bottom sous la zone analogique et sous la puissance ;
   - limiter les vias ;
   - reprendre à la main ce qui est vilain : `delnet.js` + `power.py`/`hand.py` + `route.js` en mode KEEP.
4. Supprimer les objets `TMP_*` et les fills temporaires (§5), ainsi que `AUTO_GND_L2`.
5. **Pours** (`pcb_PrimitivePour.create`, puis `rebuildAllCopperRegions`), séparation GND/AGND :

   Région AGND (identique Top et Bottom) :
   ```
   (64.5,0) → (64.5,17.4) → (67.6,17.4) → (67.6,19.15) → (69.0,19.15) → (69.0,23.75) → (70.5,23.75) → (70.5,45) → (90,45) → (90,0)
   ```
   - GND = reste de la carte.
   - **Seule liaison GND/AGND : `R_GND_TIE`**.
   - Vias de couture GND et AGND le long des bords et autour de la zone analogique (pas d'environ 3 mm, en évitant la séparation).
   - Vérifier que chaque pastille GND/AGND est raccordée, par ratlines ou DRC « net non connecté ». Ajouter des vias de descente où il en manque, en particulier les 9 pastilles du pad 39 de l'ESP32 : le pour Top sous le module les relie aux 4 vias.
6. Sérigraphie :
   - titres de blocs (PROTECTION, AMP SWITCH, 5V BUCK, SOFT-LATCH, 3V3, USB/UART, AUDIO A3V3) ;
   - repères de broches des connecteurs ;
   - désignateurs hors pastilles (32 mil).
7. `pcb_Drc.checkDetailed({includeGroups:true})` jusqu'à **0 erreur**. Règle de garde 6 mil, via 0,6/0,3 mm.
8. Sauvegarder, `session close --destroy`, puis, **seulement si la GUI de l'utilisateur est fermée** (`session list`), copier le `.epcb2` final dans `hardware/Volti/pcb/` et lancer `format validate`. Mettre à jour `CONTEXT.md` (ligne hardware `PCB_Volti_Core` : 90 × 45, zones, DRC), commit, et push si l'utilisateur le demande.
9. Réponse finale à l'utilisateur (en français, concise), avec deux recommandations à mentionner :
   - **boucle de masse ampli** : `J_AUDIO_OUT.AGND` + `J_AMP_OUT.GND` relient la masse de l'ampli par deux chemins. Envisager `R_GND_TIE` → environ 10 Ω (ground lift) si un bourdonnement apparaît. C'est une modification de schéma, à faire valider ;
   - `J_DMX` est proche de la zone audio au bord sud : son GND reste côté numérique.
