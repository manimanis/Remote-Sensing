#include "rmtsensing/satellite_data.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace rmtsensing {

std::string to_string(BandType type) {
    switch (type) {
    case BandType::CoastalAerosol: return "CoastalAerosol";
    case BandType::Blue: return "Blue";
    case BandType::Green: return "Green";
    case BandType::Red: return "Red";
    case BandType::RedEdge: return "RedEdge";
    case BandType::NIR: return "NIR";
    case BandType::SWIR1: return "SWIR1";
    case BandType::SWIR2: return "SWIR2";
    case BandType::Thermal: return "Thermal";
    case BandType::Panchromatic: return "Panchromatic";
    case BandType::Alpha: return "Alpha";
    default: return "Unknown";
    }
}

ProjectionInfo ProjectionInfo::wgs84() {
    ProjectionInfo info;
    info.epsg_code = 4326;
    info.crs_name = "WGS 84";
    info.authority = "EPSG";
    info.proj_string = "+proj=longlat +datum=WGS84 +no_defs";
    info.wkt = "GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563]],"
               "PRIMEM[\"Greenwich\",0],UNIT[\"degree\",0.0174532925199433]]";
    return info;
}

ProjectionInfo ProjectionInfo::utm(int zone, bool northern_hemisphere) {
    ProjectionInfo info;
    if (zone < 1 || zone > 60) {
        throw std::invalid_argument("La zone UTM doit etre comprise entre 1 et 60.");
    }
    info.epsg_code = (northern_hemisphere ? 32600 : 32700) + zone;
    info.crs_name = "WGS 84 / UTM zone " + std::to_string(zone) + (northern_hemisphere ? "N" : "S");
    info.authority = "EPSG";
    std::ostringstream proj;
    proj << "+proj=utm +zone=" << zone << (northern_hemisphere ? "" : " +south")
         << " +datum=WGS84 +units=m +no_defs";
    info.proj_string = proj.str();
    return info;
}

std::pair<double, double> GeoTransform::pixel_to_geo(double col, double row) const noexcept {
    const double gx = origin_x + col * pixel_size_x + row * rotation_x;
    const double gy = origin_y + col * rotation_y + row * pixel_size_y;
    return {gx, gy};
}

std::pair<double, double> GeoTransform::geo_to_pixel(double geo_x, double geo_y) const noexcept {
    const double det = pixel_size_x * pixel_size_y - rotation_x * rotation_y;
    if (std::abs(det) < 1e-18) {
        return {0.0, 0.0};
    }
    const double dx = geo_x - origin_x;
    const double dy = geo_y - origin_y;
    const double col = (dx * pixel_size_y - dy * rotation_x) / det;
    const double row = (-dx * rotation_y + dy * pixel_size_x) / det;
    return {col, row};
}

bool GeoTransform::is_identity() const noexcept {
    return std::abs(origin_x) < 1e-12 && std::abs(origin_y) < 1e-12 &&
           std::abs(pixel_size_x - 1.0) < 1e-12 && std::abs(pixel_size_y + 1.0) < 1e-12 &&
           std::abs(rotation_x) < 1e-12 && std::abs(rotation_y) < 1e-12;
}

BoundingBox GeoMetadata::bounds(std::size_t width, std::size_t height) const noexcept {
    const auto p0 = transform.pixel_to_geo(0.0, 0.0);
    const auto p1 = transform.pixel_to_geo(static_cast<double>(width), 0.0);
    const auto p2 = transform.pixel_to_geo(0.0, static_cast<double>(height));
    const auto p3 = transform.pixel_to_geo(static_cast<double>(width), static_cast<double>(height));

    BoundingBox box;
    box.min_x = std::min({p0.first, p1.first, p2.first, p3.first});
    box.max_x = std::max({p0.first, p1.first, p2.first, p3.first});
    box.min_y = std::min({p0.second, p1.second, p2.second, p3.second});
    box.max_y = std::max({p0.second, p1.second, p2.second, p3.second});
    return box;
}

SatelliteImage::SatelliteImage(std::size_t width, std::size_t height, std::size_t num_bands,
                               float fill_value)
    : width_(width), height_(height), bands_(num_bands),
      data_(width * height * num_bands, fill_value) {
    ensure_default_band_metadata();
}

float& SatelliteImage::at(std::size_t band, std::size_t row, std::size_t col) {
    if (band >= bands_ || row >= height_ || col >= width_) {
        throw std::out_of_range("Indice de pixel hors limites dans SatelliteImage::at");
    }
    return data_[band * (width_ * height_) + row * width_ + col];
}

float SatelliteImage::at(std::size_t band, std::size_t row, std::size_t col) const {
    if (band >= bands_ || row >= height_ || col >= width_) {
        throw std::out_of_range("Indice de pixel hors limites dans SatelliteImage::at const");
    }
    return data_[band * (width_ * height_) + row * width_ + col];
}

float* SatelliteImage::band_data(std::size_t band) {
    if (band >= bands_) {
        throw std::out_of_range("Indice de bande hors limites");
    }
    return data_.data() + band * (width_ * height_);
}

const float* SatelliteImage::band_data(std::size_t band) const {
    if (band >= bands_) {
        throw std::out_of_range("Indice de bande hors limites");
    }
    return data_.data() + band * (width_ * height_);
}

SatelliteImage SatelliteImage::extract_band(std::size_t band) const {
    if (band >= bands_) {
        throw std::out_of_range("Impossible d'extraire une bande hors limites");
    }
    SatelliteImage out(width_, height_, 1);
    const std::size_t n = pixel_count();
    std::copy_n(band_data(band), n, out.band_data(0));
    out.metadata_ = metadata_;
    out.metadata_.bands.clear();
    if (band < metadata_.bands.size()) {
        out.metadata_.bands.push_back(metadata_.bands[band]);
    } else {
        out.ensure_default_band_metadata();
    }
    return out;
}

std::vector<std::uint8_t> SatelliteImage::to_rgb8(float min_val, float max_val) const {
    std::vector<std::uint8_t> rgb(width_ * height_ * 3, 0);
    if (empty()) return rgb;

    const float span = (std::abs(max_val - min_val) < 1e-6f) ? 1.0f : (max_val - min_val);
    const auto clamp_u8 = [min_val, span](float v) -> std::uint8_t {
        if (!std::isfinite(v)) return 0;
        const float norm = (v - min_val) / span;
        const float scaled = std::clamp(norm * 255.0f, 0.0f, 255.0f);
        return static_cast<std::uint8_t>(std::lround(scaled));
    };

    const std::size_t b0 = 0;
    const std::size_t b1 = (bands_ >= 2) ? 1 : 0;
    const std::size_t b2 = (bands_ >= 3) ? 2 : 0;

    for (std::size_t r = 0; r < height_; ++r) {
        for (std::size_t c = 0; c < width_; ++c) {
            const std::size_t idx = (r * width_ + c) * 3;
            rgb[idx + 0] = clamp_u8(at(b0, r, c));
            rgb[idx + 1] = clamp_u8(at(b1, r, c));
            rgb[idx + 2] = clamp_u8(at(b2, r, c));
        }
    }
    return rgb;
}

SatelliteImage SatelliteImage::from_rgb8(const std::uint8_t* rgb, std::size_t width,
                                         std::size_t height) {
    SatelliteImage img(width, height, 3);
    for (std::size_t r = 0; r < height; ++r) {
        for (std::size_t c = 0; c < width; ++c) {
            const std::size_t idx = (r * width + c) * 3;
            img.at(0, r, c) = static_cast<float>(rgb[idx + 0]); // R
            img.at(1, r, c) = static_cast<float>(rgb[idx + 1]); // G
            img.at(2, r, c) = static_cast<float>(rgb[idx + 2]); // B
        }
    }
    img.ensure_default_band_metadata();
    return img;
}

SatelliteImage SatelliteImage::from_gray8(const std::uint8_t* gray, std::size_t width,
                                          std::size_t height) {
    SatelliteImage img(width, height, 1);
    for (std::size_t i = 0; i < width * height; ++i) {
        img.data_[i] = static_cast<float>(gray[i]);
    }
    img.ensure_default_band_metadata();
    return img;
}

SatelliteImage::BandStats SatelliteImage::compute_band_stats(std::size_t band) const {
    BandStats stats;
    const float* ptr = band_data(band);
    const std::size_t n = pixel_count();
    if (n == 0) return stats;

    double min_v = std::numeric_limits<double>::infinity();
    double max_v = -std::numeric_limits<double>::infinity();
    double sum = 0.0;
    std::size_t count = 0;

    const auto band_nodata =
        (band < metadata_.bands.size() && metadata_.bands[band].nodata.has_value())
            ? metadata_.bands[band].nodata
            : metadata_.nodata;

    for (std::size_t i = 0; i < n; ++i) {
        const double v = static_cast<double>(ptr[i]);
        if (!std::isfinite(v)) continue;
        if (band_nodata.has_value() && std::abs(v - *band_nodata) < 1e-6) continue;
        min_v = std::min(min_v, v);
        max_v = std::max(max_v, v);
        sum += v;
        ++count;
    }

    if (count == 0) return stats;

    stats.min = min_v;
    stats.max = max_v;
    stats.mean = sum / static_cast<double>(count);
    stats.valid_count = count;

    double var_sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double v = static_cast<double>(ptr[i]);
        if (!std::isfinite(v)) continue;
        if (band_nodata.has_value() && std::abs(v - *band_nodata) < 1e-6) continue;
        const double d = v - stats.mean;
        var_sum += d * d;
    }
    stats.stddev = std::sqrt(var_sum / static_cast<double>(count));
    return stats;
}

SatelliteImage::Histogram SatelliteImage::compute_histogram(std::size_t band, std::size_t bins,
                                                            double min_val, double max_val) const {
    Histogram h;
    if (bins == 0) bins = 256;
    h.counts.assign(bins, 0);
    h.cumulative.assign(bins, 0);
    h.min_value = min_val;
    h.max_value = max_val;

    const float* ptr = band_data(band);
    const std::size_t n = pixel_count();
    const double span = (std::abs(max_val - min_val) < 1e-12) ? 1.0 : (max_val - min_val);

    for (std::size_t i = 0; i < n; ++i) {
        const double v = static_cast<double>(ptr[i]);
        if (!std::isfinite(v)) continue;
        double norm = (v - min_val) / span;
        norm = std::clamp(norm, 0.0, 1.0);
        const std::size_t bin = std::min(
            bins - 1, static_cast<std::size_t>(norm * static_cast<double>(bins - 1) + 0.5));
        ++h.counts[bin];
    }

    std::size_t acc = 0;
    for (std::size_t i = 0; i < bins; ++i) {
        acc += h.counts[i];
        h.cumulative[i] = acc;
    }
    return h;
}

void SatelliteImage::ensure_default_band_metadata() {
    if (metadata_.bands.size() == bands_) return;
    metadata_.bands.resize(bands_);
    if (bands_ == 1) {
        metadata_.bands[0] = {
            "Gray", BandType::Panchromatic, 560.0, 200.0, 1.0, 0.0, 1500.0, 1.0, 0.0, std::nullopt};
    } else if (bands_ >= 3) {
        metadata_.bands[0] = {"Red", BandType::Red, 665.0, 30.0, 1.0,
                              0.0,   1538.0,        1.0,   0.0,  std::nullopt};
        metadata_.bands[1] = {"Green", BandType::Green, 560.0, 35.0, 1.0,
                              0.0,     1826.0,          1.0,   0.0,  std::nullopt};
        metadata_.bands[2] = {"Blue", BandType::Blue, 490.0, 65.0, 1.0,
                              0.0,    1959.0,         1.0,   0.0,  std::nullopt};
        if (bands_ >= 4) {
            metadata_.bands[3] = {"NIR", BandType::NIR, 842.0, 115.0, 1.0,
                                  0.0,   1043.0,        1.0,   0.0,   std::nullopt};
        }
        for (std::size_t b = 4; b < bands_; ++b) {
            metadata_.bands[b].name = "Band_" + std::to_string(b + 1);
            metadata_.bands[b].type = BandType::Unknown;
        }
    } else {
        for (std::size_t b = 0; b < bands_; ++b) {
            metadata_.bands[b].name = "Band_" + std::to_string(b + 1);
            metadata_.bands[b].type = BandType::Unknown;
        }
    }
}

ImageComparisonMetrics compare_images(const SatelliteImage& reference,
                                      const SatelliteImage& candidate, double peak_value) {
    if (!reference.same_geometry(candidate)) {
        throw std::invalid_argument(
            "Les deux images doivent avoir les memes dimensions et nombre de bandes.");
    }
    ImageComparisonMetrics metrics;
    const auto& a = reference.raw_data();
    const auto& b = candidate.raw_data();
    const std::size_t n = a.size();
    if (n == 0) return metrics;

    double sum_abs = 0.0;
    double sum_sq = 0.0;
    double max_d = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double d = std::abs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
        sum_abs += d;
        sum_sq += d * d;
        max_d = std::max(max_d, d);
    }

    metrics.mae = sum_abs / static_cast<double>(n);
    metrics.mse = sum_sq / static_cast<double>(n);
    metrics.max_diff = max_d;
    metrics.psnr = (metrics.mse < 1e-12)
                       ? std::numeric_limits<double>::infinity()
                       : 10.0 * std::log10((peak_value * peak_value) / metrics.mse);

    // SSIM global moyen par bande (formule standard Wang et al.)
    const double c1 = (0.01 * peak_value) * (0.01 * peak_value);
    const double c2 = (0.03 * peak_value) * (0.03 * peak_value);
    double ssim_sum = 0.0;
    for (std::size_t band = 0; band < reference.band_count(); ++band) {
        const auto sa = reference.compute_band_stats(band);
        const auto sb = candidate.compute_band_stats(band);
        const float* pa = reference.band_data(band);
        const float* pb = candidate.band_data(band);
        const std::size_t px = reference.pixel_count();
        double cov = 0.0;
        for (std::size_t i = 0; i < px; ++i) {
            cov += (static_cast<double>(pa[i]) - sa.mean) * (static_cast<double>(pb[i]) - sb.mean);
        }
        cov /= static_cast<double>(px);
        const double num = (2.0 * sa.mean * sb.mean + c1) * (2.0 * cov + c2);
        const double den = (sa.mean * sa.mean + sb.mean * sb.mean + c1) *
                           (sa.stddev * sa.stddev + sb.stddev * sb.stddev + c2);
        ssim_sum += (den > 0.0) ? (num / den) : 1.0;
    }
    metrics.ssim = ssim_sum / static_cast<double>(reference.band_count());
    return metrics;
}

} // namespace rmtsensing
