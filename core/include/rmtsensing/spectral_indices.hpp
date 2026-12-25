#pragma once

#include "rmtsensing/satellite_data.hpp"

#include <cstddef>
#include <string>

namespace rmtsensing {

enum class SpectralIndexType {
    NDVI, ///< Normalized Difference Vegetation Index : (NIR - Red) / (NIR + Red)
    NDWI, ///< Normalized Difference Water Index      : (Green - NIR) / (Green + NIR)
    NBR   ///< Normalized Burn Ratio                  : (NIR - SWIR2) / (NIR + SWIR2)
};

/// Calcule un indice spectral normalise dans [-1, 1] sous forme d'image 1-bande float32.
SatelliteImage compute_normalized_difference(const SatelliteImage& image,
                                             std::size_t band_a,
                                             std::size_t band_b,
                                             const std::string& index_name = "NDI");

/// Calcule NDVI = (NIR - Red) / (NIR + Red).
SatelliteImage compute_ndvi(const SatelliteImage& image,
                            std::size_t red_band,
                            std::size_t nir_band);

/// Calcule NDWI = (Green - NIR) / (Green + NIR).
SatelliteImage compute_ndwi(const SatelliteImage& image,
                            std::size_t green_band,
                            std::size_t nir_band);

/// Calcule NBR = (NIR - SWIR2) / (NIR + SWIR2).
SatelliteImage compute_nbr(const SatelliteImage& image,
                           std::size_t nir_band,
                           std::size_t swir2_band);

/// Convertit un indice [-1, 1] (image 1-bande) en carte coloree RGB [0, 255].
SatelliteImage colorize_index(const SatelliteImage& index_image,
                              SpectralIndexType type);

/// Cree une composition coloree (vraies ou fausses couleurs) a partir de 3 bandes.
SatelliteImage compose_false_color(const SatelliteImage& image,
                                   std::size_t r_band,
                                   std::size_t g_band,
                                   std::size_t b_band);

/// Detecte automatiquement l'indice d'une bande par son BandType (retourne -1 si absente).
int find_band_by_type(const SatelliteImage& image, BandType type);

} // namespace rmtsensing
