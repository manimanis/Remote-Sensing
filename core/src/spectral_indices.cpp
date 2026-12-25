#include "rmtsensing/spectral_indices.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace rmtsensing {

namespace {

inline float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

void write_rgb(SatelliteImage& out, std::size_t r, std::size_t c, float rv, float gv, float bv) {
    out.at(0, r, c) = std::clamp(rv, 0.0f, 255.0f);
    out.at(1, r, c) = std::clamp(gv, 0.0f, 255.0f);
    out.at(2, r, c) = std::clamp(bv, 0.0f, 255.0f);
}

} // namespace

SatelliteImage compute_normalized_difference(const SatelliteImage& image,
                                             std::size_t band_a,
                                             std::size_t band_b,
                                             const std::string& index_name) {
    if (band_a >= image.band_count() || band_b >= image.band_count()) {
        throw std::out_of_range("Indice de bande invalide pour le calcul de " + index_name);
    }

    SatelliteImage out(image.width(), image.height(), 1, 0.0f);
    out.metadata() = image.metadata();
    out.metadata().units = index_name;
    out.metadata().bands.clear();
    BandMetadata bm;
    bm.name = index_name;
    bm.type = BandType::Unknown;
    out.metadata().bands.push_back(bm);

    const float* pa = image.band_data(band_a);
    const float* pb = image.band_data(band_b);
    float* dst = out.band_data(0);
    const std::size_t n = image.pixel_count();

    for (std::size_t i = 0; i < n; ++i) {
        const float a = pa[i];
        const float b = pb[i];
        const float denom = a + b;
        if (std::abs(denom) < 1e-6f) {
            dst[i] = 0.0f;
        } else {
            dst[i] = std::clamp((a - b) / denom, -1.0f, 1.0f);
        }
    }
    return out;
}

SatelliteImage compute_ndvi(const SatelliteImage& image,
                            std::size_t red_band,
                            std::size_t nir_band) {
    return compute_normalized_difference(image, nir_band, red_band, "NDVI");
}

SatelliteImage compute_ndwi(const SatelliteImage& image,
                            std::size_t green_band,
                            std::size_t nir_band) {
    return compute_normalized_difference(image, green_band, nir_band, "NDWI");
}

SatelliteImage compute_nbr(const SatelliteImage& image,
                           std::size_t nir_band,
                           std::size_t swir2_band) {
    return compute_normalized_difference(image, nir_band, swir2_band, "NBR");
}

SatelliteImage colorize_index(const SatelliteImage& index_image,
                              SpectralIndexType type) {
    if (index_image.empty()) return index_image;
    const std::size_t w = index_image.width();
    const std::size_t h = index_image.height();
    SatelliteImage rgb(w, h, 3);
    rgb.metadata() = index_image.metadata();
    rgb.metadata().units = "RGB";
    rgb.ensure_default_band_metadata();

    for (std::size_t r = 0; r < h; ++r) {
        for (std::size_t c = 0; c < w; ++c) {
            const float v = std::clamp(index_image.at(0, r, c), -1.0f, 1.0f);
            const float t = (v + 1.0f) * 0.5f; // [0, 1]

            if (type == SpectralIndexType::NDVI) {
                // Eau (NDVI < 0 : bleu) -> sol nu (0 : beige) -> vegetation dense (> 0 : vert)
                if (t < 0.50f) {
                    const float u = t / 0.50f;
                    write_rgb(rgb, r, c, lerp(25, 165, u), lerp(65, 130, u), lerp(185, 85, u));
                } else if (t < 0.72f) {
                    const float u = (t - 0.50f) / 0.22f;
                    write_rgb(rgb, r, c, lerp(165, 220, u), lerp(130, 225, u), lerp(85, 90, u));
                } else {
                    const float u = (t - 0.72f) / 0.28f;
                    write_rgb(rgb, r, c, lerp(220, 20, u), lerp(225, 130, u), lerp(90, 35, u));
                }
            } else if (type == SpectralIndexType::NDWI) {
                // Sol sec (brun/beige) -> cyan -> bleu profond (eau)
                if (t < 0.5f) {
                    const float u = t / 0.5f;
                    write_rgb(rgb, r, c, lerp(150, 220, u), lerp(110, 225, u), lerp(70, 210, u));
                } else {
                    const float u = (t - 0.5f) / 0.5f;
                    write_rgb(rgb, r, c, lerp(220, 15, u), lerp(225, 95, u), lerp(210, 220, u));
                }
            } else {
                // NBR : zone brulee (rouge/orange) -> beige -> vegetation saine (vert)
                if (t < 0.4f) {
                    const float u = t / 0.4f;
                    write_rgb(rgb, r, c, lerp(180, 240, u), lerp(30, 140, u), lerp(25, 45, u));
                } else if (t < 0.6f) {
                    const float u = (t - 0.4f) / 0.2f;
                    write_rgb(rgb, r, c, lerp(240, 210, u), lerp(140, 215, u), lerp(45, 120, u));
                } else {
                    const float u = (t - 0.6f) / 0.4f;
                    write_rgb(rgb, r, c, lerp(210, 30, u), lerp(215, 140, u), lerp(120, 50, u));
                }
            }
        }
    }
    return rgb;
}

SatelliteImage compose_false_color(const SatelliteImage& image,
                                   std::size_t r_band,
                                   std::size_t g_band,
                                   std::size_t b_band) {
    if (r_band >= image.band_count() || g_band >= image.band_count() || b_band >= image.band_count()) {
        throw std::out_of_range("Indice de bande invalide pour la composition coloree.");
    }
    SatelliteImage out(image.width(), image.height(), 3);
    out.metadata() = image.metadata();
    out.metadata().bands.clear();
    out.metadata().bands.push_back(image.metadata().bands[r_band]);
    out.metadata().bands.push_back(image.metadata().bands[g_band]);
    out.metadata().bands.push_back(image.metadata().bands[b_band]);

    const std::size_t n = image.pixel_count();
    std::copy_n(image.band_data(r_band), n, out.band_data(0));
    std::copy_n(image.band_data(g_band), n, out.band_data(1));
    std::copy_n(image.band_data(b_band), n, out.band_data(2));
    return out;
}

int find_band_by_type(const SatelliteImage& image, BandType type) {
    const auto& bands = image.metadata().bands;
    for (std::size_t i = 0; i < bands.size() && i < image.band_count(); ++i) {
        if (bands[i].type == type) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace rmtsensing
