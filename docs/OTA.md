# Mises à jour Volti : firmware (OTA BLE) et application

Contrat partagé entre l'app (`webapp-v2/`, Claude) et le firmware (`main/`, Antigravity).
Toute modification de ce document se fait **avant** l'implémentation, des deux côtés.

## 1. Vue d'ensemble

```
GitHub Releases (dépôt public julienchavas/Volti)
  └─ manifest.json + volti-fw-<chip>-r<hw>.bin + volti.apk
        │  HTTPS (téléphone)
        ▼
   App Volti ── compare versions ── télécharge .bin ── vérifie sha256
        │  BLE (CHAR_CMD + CHAR_OTA)
        ▼
   Enceinte : ota_0 / ota_1, vérif sha256 + image, reboot, rollback auto
```

L'enceinte n'a jamais besoin d'Internet : c'est le téléphone qui fait passerelle.

## 2. Manifeste (`manifest.json`)

Adresse fixe lue par l'app :
`https://github.com/julienchavas/Volti/releases/latest/download/manifest.json`

La release marquée **Latest** doit toujours contenir un `manifest.json` décrivant la
dernière version du firmware **et** de l'app (les URL peuvent pointer vers une release
plus ancienne si l'un des deux n'a pas changé).

```json
{
  "schema": 1,
  "fw": {
    "version": "1.3.0",
    "proto": 1,
    "date": "2026-12-12",
    "minApp": "2.0.0",
    "notes": ["Ajout du DMX512", "Correctifs LED"],
    "builds": {
      "esp32-r1": { "url": "https://github.com/julienchavas/Volti/releases/download/v1.3.0/volti-fw-esp32-r1.bin", "size": 1228800, "sha256": "<64 hex>" },
      "esp32-r2": { "url": "…/volti-fw-esp32-r2.bin", "size": 1230000, "sha256": "<64 hex>" }
    }
  },
  "app": {
    "version": "2.1.0",
    "code": 21,
    "date": "2026-12-12",
    "minFw": "1.2.0",
    "notes": ["Page Mise à jour"],
    "url": "https://github.com/julienchavas/Volti/releases/download/v1.3.0/volti.apk",
    "page": "https://github.com/julienchavas/Volti/releases/latest"
  }
}
```

- **Versions** : SemVer `MAJEUR.MINEUR.CORRECTIF` (suffixe `-beta.N` toléré, inférieur à la version finale).
- **Clé de build** `"<chip>-r<hw>"` : `chip` = `esp32` | `esp32s31`, `hw` = `BOARD_VOLTI_REV`.
  L'app n'envoie **jamais** un binaire dont la clé ne correspond pas à l'enceinte.
- **`proto`** : version entière du protocole BLE, incrémentée à chaque changement
  incompatible (commande renommée, JSON modifié). `1` = première version avec `CHAR_OTA`.
- **`minApp`** : l'app refuse d'installer un firmware qui exige une app plus récente
  (elle propose d'abord la mise à jour de l'app). **`minFw`** : l'app signale que
  l'enceinte doit être mise à jour pour profiter de tout.
- Génération : `tools/make_release_manifest.py` (calcule taille + sha256).

## 3. Version de l'enceinte

Version firmware = `PROJECT_VER` (`CMakeLists.txt` : `set(PROJECT_VER "1.3.0")`, lue
via `esp_app_get_description()->version`). Le tag Git de release reprend cette version (`v1.3.0`).

## 4. Caractéristique `CHAR_OTA`

UUID `a2d0000a-5a3c-4f2e-9b10-1234567890ab` — **Read / Notify (+ CCCD) / Write Without Response**.

### 4.1 Lecture / notification (JSON ≤ 200 o)

```json
{"fw":"1.3.0","chip":"esp32","hw":1,"proto":1,"idf":"v6.1.1","part":"ota_0",
 "max":1572864,"st":0,"off":0,"sz":0,"err":0}
```

| Clé | Sens |
| :-- | :-- |
| `fw`, `chip`, `hw`, `proto`, `idf` | Identité de l'enceinte (cf. §2-3) |
| `part` | Partition en cours d'exécution (`ota_0`, `ota_1`, `factory`) |
| `max` | Taille max d'une image (taille de la partition OTA libre) |
| `st` | `0` repos · `1` réception · `2` vérification · `3` terminé (redémarrage dans ~1,5 s) · `4` erreur |
| `off` | Octets reçus **et écrits** en flash (acquittement) |
| `sz` | Taille annoncée par `ota begin` |
| `err` | `0` aucune · `1` taille invalide · `2` sha256 différent · `3` image invalide (en-tête, puce) · `4` écriture flash · `5` délai dépassé (aucune donnée 15 s) · `6` occupé / mémoire · `7` annulé |

Notifier au moins : à chaque changement de `st`, puis **tous les 4096 octets écrits** (et à la fin).

### 4.2 Commandes (`CHAR_CMD` / CLI, préfixe `#id` et REPLY habituels)

| Commande | Effet |
| :-- | :-- |
| `ota` | Affiche l'état (même JSON) |
| `ota begin <taille> <sha256 hex> [version]` | `esp_ota_begin` sur la partition libre → `st=1`, `off=0` (refus `err=1` si `taille > max`) |
| `ota end` | Exige `off == sz` → `st=2`, vérifie sha256 calculé au fil de l'eau + `esp_ota_end` → `esp_ota_set_boot_partition` → `st=3` → `esp_restart()` après ~1,5 s |
| `ota abort` | `esp_ota_abort`, `st=0`, `err=7` |
| `ota confirm` | (optionnel, debug) `esp_ota_mark_app_valid_cancel_rollback()` |

### 4.3 Données (écriture sans réponse sur `CHAR_OTA`)

Paquet binaire : `offset` (uint32 **little-endian**, 4 o) + données (≤ `MTU − 3 − 4`, l'app envoie au plus 496 o).

- Le firmware n'accepte que `offset == off` attendu ; tout autre paquet est **ignoré**
  et provoque une notification de `off` (resynchronisation, pas une erreur).
- L'écriture flash se fait **hors tâche Bluedroid** (file/ring buffer → tâche dédiée cœur 0),
  comme `BleCmd`.
- Contrôle de flux côté app : au plus **8 Kio non acquittés** ; sans progression de `off`
  pendant 3 s, l'app reprend à partir du dernier `off` notifié ; abandon après 5 reprises.
- L'app n'envoie `ota end` qu'après avoir reçu `off == sz`.

### 4.4 Sûreté

- `partitions.csv` : `nvs`, `otadata` (0x2000), `phy_init`, `ota_0` et `ota_1` (≈ 1,5 Mo chacune)
  — **changement de table = dernier flash USB obligatoire**.
- `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` : la nouvelle image se valide
  (`esp_ota_mark_app_valid_cancel_rollback`) une fois le serveur GATT démarré et ~10 s sans crash ;
  sinon le bootloader revient à l'ancienne au prochain reset.
- Pendant `st=1..2` : refuser `reset`, `btmode`, `reboot` ; l'audio peut continuer.
- Plus tard : signature d'image (Secure Boot v2 ou ECDSA applicative).

## 5. Application Android (APK)

- L'app compare `app.code` (Android `versionCode`) — ou à défaut `app.version` — à la sienne.
- Si plus récente : bandeau « Nouvelle version » → ouvre `app.page` dans le navigateur
  (Android demande d'autoriser l'installation). Pas de téléchargement intégré pour l'instant.
- **Prérequis** : APK signées avec une **clé de release fixe** (keystore hors dépôt),
  sinon Android refuse d'installer par-dessus la version existante.
- Ordre conseillé : **app d'abord, puis firmware**.

## 6. Publier une version

1. Firmware : monter `PROJECT_VER`, `idf.py build` pour chaque cible (`esp32` r1/r2…),
   copier `build/a2dp_dsp.bin` en `volti-fw-<chip>-r<hw>.bin`.
2. App : monter `version` (`package.json`) et `versionCode`/`versionName`
   (`android/app/build.gradle`), construire l'APK de release signée → `volti.apk`.
3. `python3 tools/make_release_manifest.py --tag v1.3.0 --fw-version 1.3.0 --proto 1 --app-version 2.1.0 --app-code 21 volti-fw-*.bin volti.apk`
4. Créer la release GitHub `v1.3.0` (marquée Latest) avec les `.bin`, `volti.apk` et `manifest.json`.
