# Changelog

## [2.0.0] - 2026-12-25 (Version majeure)

### Rupture d'API / Format (Breaking Changes)
- Nouvelle bibliothèque indépendante `rmtsensing_core` (C++20, sans dépendance graphique) remplaçant les classes MFC `CBitmapManipulations` / `CLookUpTables`.
- Représentation interne unifiée en virgule flottante planaire (`SatelliteImage`, 1 à N bandes) compatible 8-bit, 16-bit et float32.
- Nouveau format de métadonnées sidecar JSON (`*.meta.json`) et manifestes de reproductibilité (`*.pipeline.json`).
- Migration de l'interface graphique C++ MFC (Visual Studio 6) vers **Qt 6** (`app/qt/`).

### Ajouté
- **Filtres modernes** : correction gamma, CLAHE, contraste adaptatif local (ACE), netteté (Unsharp Mask), réduction du bruit (gaussien, médian, bilatéral), égalisation globale d'histogramme, normalisation spectrale (min-max, percentile, z-score).
- **Données satellite structurées** : support GeoTIFF (via `libtiff`, tags `ModelPixelScale`, `ModelTiepoint`, `GeoKeyDirectory` EPSG), BMP 24-bit, PPM/PGM, bandes spectrales typées, projections (WGS84 / UTM) et transformations affines.
- **Pipeline reproductible** : chargement → calibration radiométrique (`radiance` / `toa_reflectance`) → correction atmosphérique (`dos1`) → filtrage → export avec checksum FNV-64.
- **Mode ligne de commande (CLI)** : `rmtsensing_cli` pour traitement unitaire, par lots (répertoire), inspection de métadonnées, comparaison visuelle (MAE/MSE/PSNR/SSIM) et exécution depuis fichier JSON.
- **Tests** : suites unitaires et d'intégration GoogleTest (`tests/`).
- **CI** : workflow GitHub Actions (`.github/workflows/ci.yml`) pour compilation, tests, `clang-format` et `cppcheck`.
- **Exemples & données** : générateur déterministe `examples/generate_samples.cpp`, configuration JSON `examples/pipeline_forest_fire.json`, jeu de données synthétique dans `data/` et captures avant/après dans `docs/images/`.

### Préservé
- Les fichiers historiques C++ MFC (Visual Studio 6) sont conservés à la racine pendant la transition.
- Toutes les fonctionnalités historiques ont été portées dans `rmtsensing_core` : expansions linéaire, linéaire saturée, logarithmique, exponentielle, linéaire segmentée, histogrammes / histogrammes cumulés et séparation des composantes RGB.

## [1.0.0] - Version initiale MFC
- Application Visual Studio 6 C++ MFC pour l'amélioration d'images BMP 24-bit.
