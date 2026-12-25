# Migration C++ MFC → Qt 6

Ce document décrit la correspondance entre l'architecture historique Visual Studio 6 (MFC) et la nouvelle architecture **v2.0.0**.

| Ancien composant MFC | Nouveau composant v2.0.0 | Rôle |
|---|---|---|
| `CBitmapManipulations` | `rmtsensing::SatelliteImage` + `io.hpp` | Stockage planaire multibande float32, I/O GeoTIFF/BMP/PPM/PGM |
| `CLookUpTables` | `rmtsensing::ImageFilter` + `apply_lut` | Interface polymorphique sans GUI |
| `CLinearExpansion` | `LinearExpansionFilter` | Expansion linéaire min/max ou manuelle |
| `CSaturatingLinearExpansion` | `SaturatingLinearExpansionFilter` | Expansion linéaire avec saturation par percentiles |
| `CLogarithmicExpansion` | `LogarithmicExpansionFilter` | Expansion logarithmique |
| `CExponentialExpansion` | `ExponentialExpansionFilter` | Expansion exponentielle |
| `CPieceWiseLinearExpansion` | `PiecewiseLinearExpansionFilter` | Expansion linéaire segmentée multi-points |
| `CPictureHistogrammeView` | `rmtsensing::gui::HistogramWidget` | Tracé temps réel RGB et histogramme cumulé |
| `CRmtSensingFrame` / `View` / `Doc` | `rmtsensing::gui::MainWindow` | Fenêtre principale Qt 6 multiplateforme |
| `CComposanteR/G/B` | `SatelliteImage::extract_band()` + `MainWindow::showRgbSplit()` | Séparation des composantes R, G, B |
