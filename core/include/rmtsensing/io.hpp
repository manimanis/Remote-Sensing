#pragma once

#include "rmtsensing/satellite_data.hpp"

#include <string>

namespace rmtsensing {

enum class ImageFormat {
    Auto,
    GeoTIFF,
    BMP,
    PPM,
    PGM
};

/// Detection automatique du format depuis l'extension de fichier.
ImageFormat detect_image_format(const std::string& path);

/// Lecture d'une image satellite (GeoTIFF, BMP 24-bit, PPM/PGM).
/// Charge aussi automatiquement le fichier sidecar `<path>.meta.json` s'il existe.
SatelliteImage load_image(const std::string& path, ImageFormat format = ImageFormat::Auto);

/// Sauvegarde d'une image satellite (GeoTIFF, BMP 24-bit, PPM/PGM).
/// Ecrit aussi le fichier sidecar `<path>.meta.json` si write_metadata_sidecar == true.
void save_image(const SatelliteImage& image, const std::string& path,
                ImageFormat format = ImageFormat::Auto,
                bool write_metadata_sidecar = true);

/// Lecture / ecriture des metadonnees geographiques et spectrales au format JSON.
void save_metadata_json(const GeoMetadata& metadata, const std::string& json_path);
GeoMetadata load_metadata_json(const std::string& json_path);

} // namespace rmtsensing
