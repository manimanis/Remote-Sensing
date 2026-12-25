# Tutoriel d’utilisation étape par étape — Remote-Sensing v2.0.0

Ce tutoriel vous guide de bout en bout pour prendre en main **Remote-Sensing Studio** (interface graphique Qt 6 et outil ligne de commande) sur le jeu de données fourni dans `data/`.

---

## Prérequis & lancement

### Option A — Interface graphique Qt 6

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
.\build\rmtsensing_qt.exe
```

### Option B — Outil ligne de commande (CLI)

Une fois compilé, l’exécutable est disponible dans `build\rmtsensing_cli.exe`.

---

## Étape 1 — Ouvrir une image satellite et lire les métadonnées

1. Dans la barre d’outils, cliquez sur **Ouvrir** (ou `Ctrl+O`).
2. Sélectionnez `data\sample_forest_raw.tif`.
3. Observez deux zones clés :
   - **Panneau de droite (en bas)** : capteur (`Sentinel-2A-Synthetic`), dimensions (`256×256`, 3 bandes), projection (`EPSG:32631 / WGS 84 / UTM zone 31N`), et statistiques `min / max / mean` par bande.
   - **Barre d’état (tout en bas à droite)** : déplacez la souris sur l’image pour lire en direct :
     ```text
     Px(120, 84) | Geo(513200.0, 4814160.0) | [82.0, 95.0, 68.0]
     ```

---

## Étape 2 — Explorer l’image (Zoom & Pan)

- **Zoomer / dézoomer** : utilisez la **molette de la souris** (le zoom reste centré sur votre curseur).
- **Se déplacer** : faites un **cliquer-glisser** gauche sur l’image.
- **Revenir à la vue initiale** : cliquez sur **Zoom 1:1** (ou `Ctrl+0`).

---

## Étape 3 — Appliquer et enchaîner des filtres

Le panneau **Filtres & Pipeline** permet d’enchaîner plusieurs traitements :

1. **Réduire le bruit du capteur**
   - Sélectionnez **Reduction du bruit (Bilateral)** dans **Filtre :**.
   - Cliquez sur **Appliquer le filtre**.
2. **Rehausser le contraste local**
   - Sélectionnez **CLAHE**.
   - Réglez **Paramètre :** à **`2.2`**.
   - Cliquez sur **Appliquer le filtre**.
3. **Accentuer les contours**
   - Sélectionnez **Nettete (Unsharp Mask)**.
   - Réglez **Paramètre :** à **`0.7`**.
   - Cliquez sur **Appliquer le filtre**.

### Annuler ou rétablir un essai
- **Annuler (`Ctrl+Z`)** : revient à l’étape précédente (historique jusqu’à 20 états).
- **Rétablir (`Ctrl+Y`)** : réapplique l’étape annulée.
- **Original** : restaure l’image brute chargée au départ.

---

## Étape 4 — Comparer Avant / Après avec le slider

1. Cochez **Comparer Avant / Apres** dans le panneau de droite.
2. Une ligne verticale bleue apparaît au centre de l’image :
   - **À gauche** : l’image originale (**Avant**).
   - **À droite** : l’image traitée (**Apres**).
3. Faites glisser la poignée bleue de gauche à droite pour comparer précisément la forêt, la rivière et le foyer d’incendie.

---

## Étape 5 — Exécuter un pipeline reproductible complet

1. Cliquez sur **Original** pour repartir de l’image brute.
2. Dans **Filtres & Pipeline**, configurez :
   - **Calibration :** `Aucune` (ou `Radiance` / `Reflectance TOA` si votre scène est calibrable)
   - **Atmospherique :** `DOS1 (Dark Object Subtraction)`
   - **Filtre :** `CLAHE`
3. Cliquez sur **Executer pipeline complet**.
4. La barre d’état affiche la durée d’exécution et le **checksum FNV-64** garantissant que deux exécutions identiques produisent exactement le même résultat.

---

## Étape 6 — Calculer un indice spectral (NDVI / NDWI / NBR) et séparer RGB

### Indices spectraux
1. Dans le groupe **Indices spectraux**, choisissez :
   - **NDVI (Vegetation)** : bleu = eau, beige = sol nu, vert = végétation dense.
   - **NDWI (Eau)** : beige = sec, bleu = eau.
   - **NBR (Incendies / Brulures)** : rouge/orange = zones brûlées, vert = végétation saine.
2. Cliquez sur **Calculer**.

### Composantes RGB
- Cliquez sur **RGB** dans la barre d’outils (ou **Outils → Separer les composantes RGB**) pour ouvrir les bandes **Rouge**, **Vert** et **Bleu** dans trois fenêtres séparées.

---

## Étape 7 — Enregistrer votre résultat

1. Cliquez sur **Enregistrer** (`Ctrl+S`).
2. Choisissez un format :
   - **GeoTIFF (`.tif`)** : conserve la projection `EPSG:32631` et le `GeoTransform`.
   - **BMP / PPM / PGM** : export visuel standard.
3. Un fichier sidecar **`<nom>.meta.json`** est automatiquement écrit avec toutes les métadonnées géographiques et spectrales.

---

## Étape 8 — Automatiser avec la ligne de commande (CLI)

Toutes les opérations existent aussi en script / batch :

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH

# 1. Lister tous les filtres
.\build\rmtsensing_cli.exe --list-filters

# 2. Inspecter une image GeoTIFF
.\build\rmtsensing_cli.exe --info data\sample_forest_raw.tif

# 3. Exécuter un pipeline reproductible depuis un fichier JSON
.\build\rmtsensing_cli.exe --config examples\pipeline_forest_fire.json

# 4. Traiter tout un dossier d'images en lot
.\build\rmtsensing_cli.exe --input data --output out --atmospheric dos1 `
  --filter denoise:bilateral,1,1.2,15 `
  --filter spectral_norm:minmax,0,255 `
  --filter clahe:8,8,2.2 `
  --filter sharpen:0.7,1.0

# 5. Générer une carte NDVI colorisée
.\build\rmtsensing_cli.exe --input data\sample_forest_raw.tif `
  --output out\ndvi.bmp --index ndvi --colorize

# 6. Comparer deux images numériquement (MAE, MSE, PSNR, SSIM)
.\build\rmtsensing_cli.exe --compare data\sample_forest_raw.bmp data\sample_forest_processed.bmp
```

---

## Étape 9 — Générer un paquet Windows autonome

Pour distribuer l’application sans demander d’installer MSYS2 ou Qt 6 :

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package_windows.ps1
```

L’archive prête à partager est créée dans `dist\RemoteSensing-2.0.0-win64.zip`.
