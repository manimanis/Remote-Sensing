# Remote-Sensing v2.0.0

Application multiplateforme de traitement d'images satellite, modernisée depuis **C++ MFC (Visual Studio 6)** vers une architecture **C++20 / Qt 6** modulaire, testable et reproductible.

## Aperçu avant / après

![Comparaison avant / après](docs/images/comparison_before_after.bmp)

*À gauche : scène satellite synthétique brute (`data/sample_forest_raw.bmp`) avec voile atmosphérique et bruit. À droite : sortie du pipeline reproductible (`DOS1 → débruitage bilatéral → normalisation → CLAHE → netteté`).*

## Architecture

- `core/` — Bibliothèque indépendante **`rmtsensing_core`** (zéro dépendance GUI) :
  - `satellite_data.hpp/.cpp` : `SatelliteImage`, bandes spectrales, projections (`EPSG`, WGS84, UTM), `GeoTransform`, statistiques, histogrammes et métriques de comparaison (`MAE`, `MSE`, `PSNR`, `SSIM`).
  - `filters.hpp/.cpp` : filtres historiques préservés (expansions linéaire, saturée, log, exp, segmentée) et filtres modernes (gamma, égalisation, **CLAHE**, contraste adaptatif, netteté, réduction du bruit, normalisation spectrale).
  - `io.hpp/.cpp` : lecture/écriture **GeoTIFF** (`libtiff`), BMP 24-bit, PPM/PGM et métadonnées JSON (`*.meta.json`).
  - `pipeline.hpp/.cpp` : pipeline reproductible `chargement → calibration → correction atmosphérique (DOS1) → filtrage → export` avec checksum FNV-64.
- `cli/` — Outil ligne de commande **`rmtsensing_cli`** pour le traitement par lots.
- `app/qt/` — Interface graphique moderne **Qt 6** (`MainWindow`, `HistogramWidget`).
- `tests/` — Tests unitaires et d'intégration **GoogleTest**.
- `examples/` — Générateur de données synthétiques et exemples de configuration JSON.
- `docs/` — Documentation d'utilisation et guide de migration MFC → Qt.
- Racine (`*.cpp`, `*.h`, `RmtSensing.dsw`, ...) — Code legacy **MFC** préservé pendant la transition.

## Compilation rapide (CMake)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Options CMake :
- `-DRMT_BUILD_QT=ON/OFF` (application Qt 6)
- `-DRMT_BUILD_TESTS=ON/OFF` (tests GoogleTest)
- `-DRMT_ENABLE_LIBTIFF=ON/OFF` (support GeoTIFF)

## Utilisation CLI (traitement par lots)

```bash
# Lister les filtres disponibles
./build/rmtsensing_cli --list-filters

# Inspecter une scène satellite et ses métadonnées
./build/rmtsensing_cli --info data/sample_forest_raw.tif

# Exécuter un pipeline reproductible depuis JSON
./build/rmtsensing_cli --config examples/pipeline_forest_fire.json

# Traiter un répertoire entier en lot
./build/rmtsensing_cli --input data/ --output out/ --atmospheric dos1 \
  --filter clahe:8,8,2.0 --filter sharpen:0.8,1.0

# Comparer deux images (PSNR, SSIM, MAE)
./build/rmtsensing_cli --compare data/sample_forest_raw.bmp data/sample_forest_processed.bmp
```

## Documentation

- [Tutoriel d'utilisation étape par étape](docs/TUTORIAL.md)
- [Guide d'utilisation complet](docs/USAGE.md)
- [Guide de migration MFC → Qt 6](docs/MIGRATION_MFC_TO_QT.md)
- [Journal des modifications (v2.0.0)](CHANGELOG.md)

## Licence

MIT License
