# Charte Graphique — Volti Acoustics

**Référence visuelle :** Inspirée des interfaces audio haut de gamme (*Sony Sound Connect*, *Bose Music*).  
**Positionnement :** Acoustique contemporaine, sombre, tactile et précise. L'interface privilégie la lisibilité en environnement peu éclairé, la hiérarchie visuelle des contrôles temps réel et la clarté des courbes fréquentielles.

---

## 1. Palette de Couleurs (Design Tokens)

L'architecture chromatique repose sur un fond carbone profond relevé par des surfaces mates superposées, des bordures translucides subtiles et un système d'accents sémantiques strictement attribués par domaine fonctionnel.

### 1.1 Fonds & Surfaces (Dark Mode Exclusif)

| Token CSS | Code Hex / RGBA | Rôle & Usage |
| :--- | :--- | :--- |
| `--bg` | `#08090c` | Fond principal de l'application (`body`). Noir carbone très profond. |
| `--surface` | `#12141a` | Conteneur de base des cartes (`.card`), pilules inactives et barre de navigation. |
| `--surface-elev` | `#181b23` | Éléments surélevés : tuiles de presets, boutons secondaires, curseurs actifs. |
| `Hero Gradient` | `linear-gradient(180deg, #171a22, #111319)` | Dégradé vertical de la carte produit principale (`.hero-card`). |
| `Canvas / Input` | `#0a0c10` | Fond des zones techniques : analyseur de spectre, champs texte, sélecteur segmenté, logs. |
| `Ambient Glow` | `radial-gradient(..., rgba(226, 184, 87, 0.11), transparent 70%)` | Halo lumineux diffus en haut de l'écran apportant de la profondeur. |

### 1.2 Bordures & Séparateurs

| Token CSS | Valeur | Usage |
| :--- | :--- | :--- |
| `--border` | `rgba(255, 255, 255, 0.08)` | Contour standard des cartes, champs de formulaire et séparateurs internes. |
| `--border-strong` | `rgba(255, 255, 255, 0.14)` | Contour accentué pour la carte Hero, les états `:hover` et les interrupteurs. |
| `Inner Highlight` | `inset 0 1px 0 rgba(255, 255, 255, 0.05)` | Reflet supérieur de 1 px simulant le chanfrein métallique d'un boîtier audio. |

### 1.3 Typographie & Textes

| Token CSS | Code Hex | Contraste sur `--surface` | Usage |
| :--- | :--- | :--- | :--- |
| `--text` | `#f3f5f8` | ~15.8 : 1 | Titres, valeurs actives, libellés principaux. |
| `Label Soft` | `#dce2ec` | ~13.2 : 1 | Intitulés des paramètres et curseurs. |
| `--muted` | `#8a93a6` | ~5.8 : 1 | Descriptions secondaires, onglets inactifs, unités et repères de grille. |

### 1.4 Couleurs d'Accent Sémantiques

Chaque famille de traitement audio possède sa propre couleur signature pour permettre une lecture instantanée :

| Famille | Token | Hex | Teinte de fond (`-dim`) | Domaine d'application |
| :--- | :--- | :--- | :--- | :--- |
| **Or Champagne** *(Accent primaire)* | `--gold` | `#e2b857` | `rgba(226, 184, 87, 0.16)` | Identité de marque, bouton **Connecter**, volume principal, égaliseur 3 bandes, courbe principale, onglet actif. |
| **Émeraude** *(Confort & Statut)* | `--emerald` | `#10b981` | `rgba(16, 185, 129, 0.16)` | Mode **Anti-Agression Auditive**, zone d'atténuation sur le graphique, état BLE **Connecté**, potards actifs. |
| **Bleu Glacier** *(DSP & Psycho-acoustique)* | `--ice` | `#38bdf8` | `rgba(56, 189, 248, 0.14)` | Presets et enveloppe **Dynamic Bass**, paramètres experts Faust DSP (`Labo DSP`), logs système. |
| **Rouge Alerte** *(Critique / Coupure)* | `--danger` | `#ef4444` | `rgba(239, 68, 68, 0.16)` | État **DSP Bypass**, **Mute DAC**, actions de suppression. |

---

## 2. Typographie & Hiérarchie

### Familles de polices
* **Interface :** `"Inter", -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif`
* **Données techniques & CLI :** `ui-monospace, SFMono-Regular, Menlo, monospace`

### Échelle typographique

| Élément | Taille | Graisse | Interlettrage | Casse / Style |
| :--- | :--- | :--- | :--- | :--- |
| **Sur-titre marque** (`.brand-kicker`) | `0.68rem` (11 px) | `700` (Bold) | `2.0px` | `UPPERCASE` (`--gold`) |
| **Titre principal** (`h1`) | `1.45rem` (23 px) | `700` (Bold) | `-0.3px` | Casse normale |
| **Titre de carte** (`h2`) | `1.05rem` (17 px) | `600` (SemiBold) | `-0.1px` | Casse normale |
| **Sur-titre de section** (`.section-eyebrow`) | `0.65rem` (10.5 px) | `700` (Bold) | `1.4px` | `UPPERCASE` (couleur sémantique) |
| **Libellé de paramètre** | `0.85rem` (13.5 px) | `500` (Medium) | Normal | Casse normale |
| **Valeur numérique** (`.param-val`) | `0.85rem` (13.5 px) | `700` (Bold) | Normal | `font-variant-numeric: tabular-nums` (évite tout décalage horizontal lors du glissement) |
| **Code paramètre Faust** (`.param-code`) | `0.72rem` (11.5 px) | `400` (Regular) | Normal | Monospace (`--muted`) |
| **Description & aide** | `0.73rem` – `0.80rem` | `400` (Regular) | Normal | Interligne `1.3` à `1.4` |

---

## 3. Grilles, Espacements & Rayons d'Arrondi

L'application est conçue **mobile-first** avec une largeur maximale centrée de **`760px`** (`.app-shell`), offrant une ergonomie identique sur smartphone Android et écran de bureau.

### Échelle des arrondis (`border-radius`)
* **Carte Hero enceinte :** `22px`
* **Cartes standards (`.card`) :** `20px`
* **Visuel enceinte :** `18px`
* **Tuiles de presets & analyseur SVG :** `14px`
* **Champs de saisie, sélecteurs segmentés, items de profil :** `12px`
* **Boutons d'action, pilules de statut, interrupteurs :** `999px` (forme pilule complète)

### Espacements clés
* **Marge latérale conteneur :** `16px` (`96px` en bas pour dégager la barre de navigation fixe).
* **Espacement vertical entre cartes :** `14px`.
* **Padding interne des cartes :** `18px`.
* **Grille de presets :** `2 colonnes` sur mobile (`gap: 9px`), bascule automatique à `3 colonnes` à partir de `560px` de largeur.

---

## 4. Bibliothèque de Composants

### 4.1 Boutons & Contrôles d'Action
* **Bouton Primaire (`.connect-btn`) :** Dégradé doré métallique (`linear-gradient(135deg, #ecc974, #cfa242)`), texte sombre `#12100b` en gras `700`, ombre portée douce `0 4px 16px rgba(226, 184, 87, 0.22)`.
* **Bouton Secondaire (`.ghost-btn`) :** Fond `--surface`, bordure `--border`, forme pilule.
* **Bouton Bascule Pilule (`.pill-toggle`) :** Affiche l'état explicite (`ON` / `OFF`) et bascule vers la teinte sémantique associée (`danger-on`, `emerald-on`, `gold-on`).
* **Interrupteur à glissière (`.switch-wrap`) :** Dimensions `44px × 24px`, course du curseur `20px` avec transition `0.2s ease`, couleur active `--emerald`.

### 4.2 Curseurs Audio (`.param`)
* **Piste (`track`) :** Hauteur `6px`, arrondi complet, remplissage dynamique via variable CSS `--pct` entre la couleur d'accent (`--gold`, `--emerald` ou `--ice`) et le fond inactif `#232834`.
* **Poignée (`thumb`) :** Cercle blanc `#f8fafc` de `18px` de diamètre avec anneau coloré de `2px` et ombre portée.
* **Interactions :**
  * Verrouillage tactile (`onPointerDown` / `onPointerUp`) empêchant les notifications BLE entrantes de faire sauter le curseur sous le doigt.
  * Double-clic sur le curseur pour réinitialiser instantanément le paramètre à sa valeur par défaut.

### 4.3 Tuiles de Presets (`.preset-tile`)
* Surface `--surface-elev` avec mise en page verticale : titre + badge technique en haut, description courte en bas.
* **État sélectionné (`.selected`) :** Bordure illuminée (`--gold` pour les modes généraux, `--ice` pour les presets Dynamic Bass) et léger dégradé vertical teinté à 14–15 % d'opacité.

### 4.4 Analyseur de Réponse Fréquentielle (`FreqChart`)
* **Échelle fréquentielle :** Logarithmique de `20 Hz` à `20 kHz` (repères : `30, 60, 120, 250, 500, 1k, 2k, 3.5k, 6.5k, 12k`).
* **Échelle d'amplitude :** Linéaire de `-15 dB` à `+15 dB` (ligne `0 dB` pleine `#475569`, graduations `-12, -6, +6, +12 dB` en pointillés `#1c222d`).
* **Superposition des courbes :**
  1. **Courbe principale :** Trait plein `--gold` (`2.4px`) avec remplissage dégradé vertical.
  2. **Anti-Agression Auditive :**
     * *Si actif (`ON`) :* Zone ombrée `--emerald` matérialisant la poche d'atténuation entre la courbe brute et la courbe filtrée + ligne verticale repère.
     * *Si inactif (`OFF`) :* Courbe d'aperçu en pointillés `--emerald` (`5 4`) permettant de visualiser le creux avant activation.
  3. **Dynamic Bass :** Enveloppe indicative en pointillés `--ice` (`4 4`) dans le bas du spectre.
  4. **Mode Bypass :** Ligne horizontale plate rouge `--danger` à `0 dB`.

### 4.5 Navigation Basse (`.bottom-nav`)
* Barre fixe en bas d'écran avec effet verre dépoli (`background: rgba(11, 13, 18, 0.88)` + `backdrop-filter: blur(14px)`).
* Respecte les marges matérielles des smartphones (`env(safe-area-inset-bottom)`).
* Icônes vectorielles minimalistes (`20px × 20px`, trait `2px`) accompagnées de leur libellé (`Son & EQ`, `Mix & Voix`, `Labo DSP`).

---

## 5. Animations & Micro-interactions

* **Ondes acoustiques Hero (`@keyframes pulseWave`) :** Deux anneaux concentriques autour de l'icône d'enceinte s'étendent (`scale(0.95)` → `scale(1.24)`) en `2.4s` décalés de `1.2s` uniquement lorsque la source audio est active.
* **Transitions d'état :** `0.16s ease` sur les boutons et tuiles, `0.20s ease` sur les interrupteurs et bordures actives.
* **Coalescence visuelle :** Mise à jour immédiate de l'état local au toucher pour une réactivité à 60 fps, découplée de l'envoi BLE throttlé à `45 ms`.