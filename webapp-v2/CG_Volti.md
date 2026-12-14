# Charte graphique — Volti v2 (`webapp-v2/`)

Source de vérité : `src/styles.css` (tokens `:root`) et `src/ui/kit.tsx` (composants).
La charte v1 (`webapp/CG_Volti.md`) est archivée avec l'app v1 gelée : couleurs conservées, le reste a évolué.

**Inspirations :** Sony Sound Connect, Bose, Deezer, Soundbox. Interface sombre, mate et calme, loin du rendu « IA » (pas de halo, pas de dégradé décoratif, pas de contour lumineux).

## 1. Principes

1. **Épuré d'abord.** L'accueil montre uniquement les choix courants. Pour en changer, on ouvre une feuille montante (`Picker` + `Sheet`).
2. **La couleur a un sens.** L'or est réservé à ce qui est actif ou à l'action principale. Le reste est en tons neutres.
3. **Pas de contour sur les bulles.** Panneaux, tuiles, puces et champs ont `border-color: transparent`. On montre la sélection par un fond teinté (`--*-dim`), jamais par un contour.
4. **Arrondis courts** : 4, 6 ou 9 px.
5. **Une seule pièce signature : la molette de volume**, un cadran de 270° avec graduations. Ses graduations (`DialScale`) reviennent sur l'écran de connexion, nulle part ailleurs.
6. **Deux niveaux d'interface.** Le mode simple montre une phrase d'explication. Le mode Expert montre l'explication complète, les valeurs techniques en monospace, et les pages Limites, Calibration, Moteur, Codec et Console.
7. **Pas de fonction factice dans les écrans.** Les fonctions prévues sont regroupées dans Réglages › Fonctions à venir, pas sur les écrans où elles arriveront.

## 2. Couleurs

| Token | Valeur | Usage |
| :-- | :-- | :-- |
| `--bg` | `#08090c` | Fond de l'app |
| `--surface` | `#12141a` | Panneaux |
| `--surface-2` | `#181b23` | Tuiles, boutons secondaires, pistes |
| `--surface-3` | `#20242e` | Éléments élevés, survol |
| `--inset` | `#0a0c10` | Graphique, champs, console |
| `--line` / `--line-strong` | blanc 7 % / 13 % | Séparateurs internes uniquement, jamais en contour de bulle |
| `--text` / `--text-soft` | `#f3f5f8` / `#dce2ec` | Titres et valeurs / libellés |
| `--muted` / `--faint` | `#8a93a6` / `#555d6e` | Descriptions et unités / repères |

| Accent | Hex | `-dim` | Domaine |
| :-- | :-- | :-- | :-- |
| **Or** `--gold` | `#e2b857` | 14 % | Marque, action principale, volume, onglet actif, EQ, courbe principale |
| **Émeraude** `--emerald` | `#10b981` | 14 % | Confort (anti-agression, mode nuit, voix claires), connecté, synchronisé |
| **Glacier** `--ice` | `#38bdf8` | 13 % | Graves dynamiques : psycho-acoustique, AGC, moteur DSP ; loudness (correction psycho-acoustique du volume). C'est **la touche de bleu du mode simple** (étiquette « Psycho-acoustique · AGC »). |
| **Rouge** `--danger` | `#ef4444` | 14 % | Bypass, réinitialisation, suppression |

**Règle de l'accueil :** la couleur n'apparaît que sur le petit texte à droite d'un titre de section : `title-aside` en or quand c'est une action (« Personnaliser › »), en gris (`--muted`) quand c'est une information (« 24 LED »), `ice-tag` en glacier.

**Contraste :** tout texte est au moins en `--muted` (≥ 4,5:1). `--faint` est réservé aux repères non textuels.

## 3. Typographie

- **Polices** : Inter **embarquée** (`src/fonts/InterVariable-latin.woff2`, sous-ensemble latin, licence OFL dans le fichier) pour l'interface, sinon Android affiche Roboto ; `--mono` pour les valeurs techniques et la console.
- **Chiffres** : `tabular-nums` sur toutes les valeurs qui bougent.
- **Nombres** : à la française, avec virgule décimale et vrai signe moins (« −1,5 dB », « 2,5× »), via `fmt` dans `kit.tsx`.
- **Échelle** (aucune autre taille) :
  - 72 px pour la valeur de la molette ;
  - 28 px pour les titres d'écran et de l'écran de connexion ;
  - 22 px pour les titres de sous-page ;
  - 17 px pour l'app bar, les titres de section et les champs ;
  - 15 px pour le texte courant, les libellés et les valeurs ;
  - 13 px pour les libellés secondaires ;
  - 12 px pour les étiquettes ;
  - 11 px pour les onglets, les axes et les codes techniques (jamais moins).
- **Graisses** : 400, 500 et 600 ; 300 pour la molette. Pas de 700 et plus.
- **Casse** : minuscules partout, pas d'étiquette en capitales espacées. Seule exception : le mot-symbole « VOLTI » de l'écran de connexion. Interlettrage négatif seulement à partir de 22 px.
- **Écriture** : français simple et phrases courtes. Pas de jargon en mode simple.

## 4. Arrondis et espacements

| Token | Valeur | Éléments |
| :-- | :-- | :-- |
| `--r-lg` | `9px` | Panneaux, graphique |
| `--r-md` | `6px` | Boutons principaux, champs, contrôle segmenté, tuiles |
| `--r-sm` | `4px` | Puces, étiquettes |
| Cas particuliers | — | Bouton de fader 4 px, cellule PEQ 3 px, haut de la feuille montante 11 px, interrupteurs en pilule |

- **Espacements** : multiples de 4 px (2 px pour un ajustement dans un petit contrôle). Panneaux et rangées : 20 px de marge latérale.
- **Largeur** : contenu limité à 560 px, mobile d'abord.
- **Barre d'onglets** : 64 px, fixe, verre dépoli (`blur(12px)`), respecte `safe-area`.

## 5. Composants (`src/ui/kit.tsx`)

- **Structure** :
  - `Section` (titre et action à droite) ;
  - `Panel` (`pad` / `list`) ;
  - `Row` / `ToggleRow` / `Switch`.
- **Choix** :
  - `Segmented` : pouce glissant.
  - `Picker` : affiche le choix courant ; un appui ouvre `Sheet`, avec une coche sur l'option active.
- **Réglages** :
  - `Slider` : bouton de remise à zéro visible si la valeur est modifiée ; `detent` fait vibrer au passage par 0 ; remplissage `bipolar`.
  - `Fader` : vertical ; double appui pour revenir à 0.
- **`Sheet`** : feuille montante (Échap, appui sur le fond, animation de fermeture). Ses enfants reçoivent `close`.
- **`SoonRow`** : fonction future, grisée, utilisée uniquement dans la page Réglages › Fonctions à venir (liste `SOON` de `SettingsScreen.tsx`).
- **Icônes** : jeu maison (`src/ui/icons.tsx`) en trait, une icône par sens (pas la même icône pour deux fonctions différentes). `logo` est le V simplifié, utilisé là où `logo.png` est trop petit (app bar, écran de connexion). Les attributs SVG doivent être en **kebab-case**, car Preact ne convertit pas le camelCase.
- **Retour haptique** : `haptic()` sur chaque sélection et sur les crans.

## 6. Graphique de réponse (`CurveChart`)

- **Échelles** : fréquence logarithmique de 20 Hz à 20 kHz, amplitude de ±15 dB.
- **Courbes** :
  - **égaliseur** : trait or et nœuds PEQ ;
  - **confort** : poche émeraude ;
  - **graves dynamiques (maximum)** : pointillés glacier, **toujours visibles**, y compris en mode simple.
- **Légende** : sous le graphique.

## 7. Mouvement

- **Courbe** : `--ease` = `cubic-bezier(0.2, 0.7, 0.2, 1)`, partout. Exceptions : les progressions liées au temps (lecture, reconnexion) sont linéaires, et l'aperçu du bandeau LED imite les effets réels.
- **Propriétés** : on anime `transform`, l'opacité et les couleurs, jamais `width` ou `height` (indicateur d'onglet en `scaleX`).
- **Durées** :
  - entrée de vue : 0,28 s ;
  - feuille montante : 0,28 s ;
  - toasts : 0,3 s ;
  - interrupteurs et pouces : 0,2 à 0,25 s.
- **Écran de connexion** : pendant la recherche, une vague dorée de 1,6 s parcourt les graduations. Aucune autre animation en boucle (la pochette est fixe).
- **Réactivité** : l'état local change dès le toucher, et l'envoi BLE est limité en débit.
