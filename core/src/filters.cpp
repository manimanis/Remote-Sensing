#include "rmtsensing/filters.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace rmtsensing {

namespace {

inline double clamp_val(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }

double compute_percentile(std::vector<float> values, double percentile) {
    if (values.empty()) return 0.0;
    const double p = clamp_val(percentile, 0.0, 100.0) / 100.0;
    const std::size_t idx =
        static_cast<std::size_t>(std::lround(p * static_cast<double>(values.size() - 1)));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(idx),
                     values.end());
    return static_cast<double>(values[idx]);
}

std::vector<double> build_gaussian_kernel(double sigma, std::size_t& radius) {
    const double s = std::max(0.1, sigma);
    radius = std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(s * 2.5)));
    const std::size_t size = 2 * radius + 1;
    std::vector<double> kernel(size);
    double sum = 0.0;
    for (std::size_t i = 0; i < size; ++i) {
        const double x = static_cast<double>(i) - static_cast<double>(radius);
        const double w = std::exp(-(x * x) / (2.0 * s * s));
        kernel[i] = w;
        sum += w;
    }
    for (double& w : kernel)
        w /= sum;
    return kernel;
}

std::vector<float> convolve_gaussian_band(const float* src, std::size_t w, std::size_t h,
                                          double sigma) {
    std::size_t radius = 1;
    const auto kernel = build_gaussian_kernel(sigma, radius);
    std::vector<float> tmp(w * h, 0.0f);
    std::vector<float> dst(w * h, 0.0f);

    // Passe horizontale
    for (std::size_t r = 0; r < h; ++r) {
        for (std::size_t c = 0; c < w; ++c) {
            double acc = 0.0;
            for (std::size_t k = 0; k < kernel.size(); ++k) {
                const int offset = static_cast<int>(k) - static_cast<int>(radius);
                const int sc = std::clamp(static_cast<int>(c) + offset, 0, static_cast<int>(w) - 1);
                acc += static_cast<double>(src[r * w + static_cast<std::size_t>(sc)]) * kernel[k];
            }
            tmp[r * w + c] = static_cast<float>(acc);
        }
    }

    // Passe verticale
    for (std::size_t r = 0; r < h; ++r) {
        for (std::size_t c = 0; c < w; ++c) {
            double acc = 0.0;
            for (std::size_t k = 0; k < kernel.size(); ++k) {
                const int offset = static_cast<int>(k) - static_cast<int>(radius);
                const int sr = std::clamp(static_cast<int>(r) + offset, 0, static_cast<int>(h) - 1);
                acc += static_cast<double>(tmp[static_cast<std::size_t>(sr) * w + c]) * kernel[k];
            }
            dst[r * w + c] = static_cast<float>(acc);
        }
    }
    return dst;
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return s;
}

std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> parts;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, delim)) {
        parts.push_back(item);
    }
    return parts;
}

} // namespace

SatelliteImage apply_lut(const SatelliteImage& input, const std::vector<LookUpTable>& luts,
                         bool equal_channels) {
    if (luts.empty()) {
        throw std::invalid_argument("apply_lut: aucune LUT fournie.");
    }
    SatelliteImage output = input;
    const std::size_t n = output.pixel_count();
    for (std::size_t b = 0; b < output.band_count(); ++b) {
        const auto& lut = equal_channels ? luts[0] : luts[std::min(b, luts.size() - 1)];
        float* ptr = output.band_data(b);
        for (std::size_t i = 0; i < n; ++i) {
            const int v = std::clamp(static_cast<int>(std::lround(ptr[i])), 0, 255);
            ptr[i] = static_cast<float>(lut[static_cast<std::size_t>(v)]);
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// 1. Expansion lineaire (legacy MFC CLinearExpansion)
// ---------------------------------------------------------------------------

LinearExpansionFilter::LinearExpansionFilter(bool auto_range, std::vector<ControlPoints> per_band)
    : auto_range_(auto_range), per_band_(std::move(per_band)) {}

LookUpTable LinearExpansionFilter::build_lut(const ControlPoints& pts) {
    LookUpTable lut{};
    const double dx = static_cast<double>(pts.x1 - pts.x0);
    if (std::abs(dx) < 1e-12) {
        for (int i = 0; i < 256; ++i) {
            lut[static_cast<std::size_t>(i)] =
                static_cast<std::uint8_t>(std::clamp(pts.y1, 0, 255));
        }
        return lut;
    }
    const double a = static_cast<double>(pts.y1 - pts.y0) / dx;
    const double b = static_cast<double>(pts.y0) - a * static_cast<double>(pts.x0);
    for (int i = 0; i < 256; ++i) {
        const double y = clamp_val(a * i + b, 0.0, 255.0);
        lut[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::lround(y));
    }
    return lut;
}

SatelliteImage LinearExpansionFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    std::vector<LookUpTable> luts;
    luts.reserve(input.band_count());
    for (std::size_t b = 0; b < input.band_count(); ++b) {
        if (!auto_range_ && !per_band_.empty()) {
            luts.push_back(build_lut(per_band_[std::min(b, per_band_.size() - 1)]));
        } else {
            const auto stats = input.compute_band_stats(b);
            ControlPoints pts;
            pts.x0 = static_cast<int>(std::clamp(std::floor(stats.min), 0.0, 255.0));
            pts.x1 = static_cast<int>(std::clamp(std::ceil(stats.max), 0.0, 255.0));
            pts.y0 = 0;
            pts.y1 = 255;
            luts.push_back(build_lut(pts));
        }
    }
    return apply_lut(input, luts, false);
}

// ---------------------------------------------------------------------------
// 2. Expansion lineaire avec saturation (legacy MFC CSaturatingLinearExpansion)
// ---------------------------------------------------------------------------

SaturatingLinearExpansionFilter::SaturatingLinearExpansionFilter(double low_percentile,
                                                                 double high_percentile)
    : low_percentile_(low_percentile), high_percentile_(high_percentile) {}

SatelliteImage SaturatingLinearExpansionFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    SatelliteImage output = input;
    const std::size_t n = output.pixel_count();
    for (std::size_t b = 0; b < output.band_count(); ++b) {
        const float* src = input.band_data(b);
        std::vector<float> vals(src, src + n);
        const double lo = compute_percentile(vals, low_percentile_);
        const double hi = compute_percentile(vals, high_percentile_);
        const double span = (std::abs(hi - lo) < 1e-12) ? 1.0 : (hi - lo);
        float* dst = output.band_data(b);
        for (std::size_t i = 0; i < n; ++i) {
            const double norm = clamp_val((static_cast<double>(src[i]) - lo) / span, 0.0, 1.0);
            dst[i] = static_cast<float>(norm * 255.0);
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// 3. Expansion logarithmique (legacy MFC CLogarithmicExpansion)
// ---------------------------------------------------------------------------

LogarithmicExpansionFilter::LogarithmicExpansionFilter(double x0, double y0, double x1, double y1)
    : x0_(std::max(1.0, x0)), y0_(y0), x1_(std::max(x0_ + 1.0, x1)), y1_(y1) {}

LookUpTable LogarithmicExpansionFilter::build_lut(double x0, double y0, double x1, double y1) {
    LookUpTable lut{};
    const double sx0 = std::max(1.0, x0);
    const double sx1 = std::max(sx0 + 1.0, x1);
    const double b = (y1 - y0) / (std::log(sx1) - std::log(sx0));
    const double log_a = (y0 / b) - std::log(sx0);
    lut[0] = static_cast<std::uint8_t>(std::lround(clamp_val(y0, 0.0, 255.0)));
    for (int i = 1; i < 256; ++i) {
        const double y = clamp_val(b * (log_a + std::log(static_cast<double>(i))), 0.0, 255.0);
        lut[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::lround(y));
    }
    return lut;
}

SatelliteImage LogarithmicExpansionFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    return apply_lut(input, {build_lut(x0_, y0_, x1_, y1_)}, true);
}

// ---------------------------------------------------------------------------
// 4. Expansion exponentielle (legacy MFC CExponentialExpansion)
// ---------------------------------------------------------------------------

ExponentialExpansionFilter::ExponentialExpansionFilter(double x0, double y0, double x1, double y1)
    : x0_(x0), y0_(std::max(1.0, y0)), x1_(x1), y1_(std::max(y0_ + 1.0, y1)) {}

LookUpTable ExponentialExpansionFilter::build_lut(double x0, double y0, double x1, double y1) {
    LookUpTable lut{};
    const double sy0 = std::max(1.0, y0);
    const double sy1 = std::max(sy0 + 1.0, y1);
    const double denom = std::log(sy1) - std::log(sy0);
    const double b = (std::abs(denom) < 1e-12) ? 1.0 : (x1 - x0) / denom;
    const double log_a = (x0 / b) - std::log(sy0);
    for (int i = 0; i < 256; ++i) {
        const double y = clamp_val(std::exp(static_cast<double>(i) / b - log_a), 0.0, 255.0);
        lut[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(std::lround(y));
    }
    return lut;
}

SatelliteImage ExponentialExpansionFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    return apply_lut(input, {build_lut(x0_, y0_, x1_, y1_)}, true);
}

// ---------------------------------------------------------------------------
// 5. Expansion lineaire segmentee (legacy MFC CPieceWiseLinearExpansion)
// ---------------------------------------------------------------------------

PiecewiseLinearExpansionFilter::PiecewiseLinearExpansionFilter(
    std::vector<std::pair<int, int>> points)
    : points_(std::move(points)) {
    std::sort(points_.begin(), points_.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
}

LookUpTable
PiecewiseLinearExpansionFilter::build_lut(const std::vector<std::pair<int, int>>& raw_pts) {
    LookUpTable lut{};
    std::vector<std::pair<int, int>> pts = raw_pts;
    if (pts.empty()) {
        pts = {{0, 0}, {255, 255}};
    }
    std::sort(pts.begin(), pts.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    if (pts.front().first > 0) {
        pts.insert(pts.begin(), {0, 0});
    }
    if (pts.back().first < 255) {
        pts.push_back({255, 255});
    }

    for (std::size_t seg = 1; seg < pts.size(); ++seg) {
        const int x0 = std::clamp(pts[seg - 1].first, 0, 255);
        const int y0 = std::clamp(pts[seg - 1].second, 0, 255);
        const int x1 = std::clamp(pts[seg].first, 0, 255);
        const int y1 = std::clamp(pts[seg].second, 0, 255);
        if (x1 == x0) {
            lut[static_cast<std::size_t>(x0)] = static_cast<std::uint8_t>(y1);
            continue;
        }
        const double a = static_cast<double>(y1 - y0) / static_cast<double>(x1 - x0);
        const double b = static_cast<double>(y0) - a * static_cast<double>(x0);
        for (int x = x0; x <= x1; ++x) {
            lut[static_cast<std::size_t>(x)] =
                static_cast<std::uint8_t>(std::lround(clamp_val(a * x + b, 0.0, 255.0)));
        }
    }
    return lut;
}

SatelliteImage PiecewiseLinearExpansionFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    return apply_lut(input, {build_lut(points_)}, true);
}

// ---------------------------------------------------------------------------
// 6. Correction Gamma
// ---------------------------------------------------------------------------

GammaCorrectionFilter::GammaCorrectionFilter(double gamma, double max_val)
    : gamma_(gamma), max_val_(max_val) {
    if (gamma_ <= 0.0) {
        throw std::invalid_argument("Gamma doit etre strictement positif.");
    }
    if (max_val_ <= 0.0) {
        throw std::invalid_argument("max_val doit etre strictement positif.");
    }
}

SatelliteImage GammaCorrectionFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    SatelliteImage output = input;
    const double inv_gamma = 1.0 / gamma_;
    for (float& v : output.raw_data()) {
        const double norm = clamp_val(static_cast<double>(v) / max_val_, 0.0, 1.0);
        v = static_cast<float>(std::pow(norm, inv_gamma) * max_val_);
    }
    return output;
}

// ---------------------------------------------------------------------------
// 7. Egalisation d'histogramme globale
// ---------------------------------------------------------------------------

HistogramEqualizationFilter::HistogramEqualizationFilter(std::size_t bins, double max_val)
    : bins_(std::max<std::size_t>(2, bins)), max_val_(max_val) {}

SatelliteImage HistogramEqualizationFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    SatelliteImage output = input;
    const std::size_t n = input.pixel_count();
    for (std::size_t b = 0; b < input.band_count(); ++b) {
        const auto hist = input.compute_histogram(b, bins_, 0.0, max_val_);
        const std::size_t total = hist.cumulative.back();
        if (total == 0) continue;

        std::size_t cdf_min = total;
        for (std::size_t c : hist.cumulative) {
            if (c > 0) {
                cdf_min = c;
                break;
            }
        }
        const double denom = static_cast<double>(total > cdf_min ? total - cdf_min : total);
        const float* src = input.band_data(b);
        float* dst = output.band_data(b);
        for (std::size_t i = 0; i < n; ++i) {
            const double norm = clamp_val(static_cast<double>(src[i]) / max_val_, 0.0, 1.0);
            const std::size_t bin = std::min(
                bins_ - 1, static_cast<std::size_t>(norm * static_cast<double>(bins_ - 1) + 0.5));
            const double eq = static_cast<double>(hist.cumulative[bin] - cdf_min) / denom;
            dst[i] = static_cast<float>(clamp_val(eq, 0.0, 1.0) * max_val_);
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// 8. CLAHE (Contrast Limited Adaptive Histogram Equalization)
// ---------------------------------------------------------------------------

ClaheFilter::ClaheFilter(std::size_t tiles_x, std::size_t tiles_y, double clip_limit,
                         std::size_t bins, double max_val)
    : tiles_x_(std::max<std::size_t>(1, tiles_x)), tiles_y_(std::max<std::size_t>(1, tiles_y)),
      clip_limit_(std::max(0.1, clip_limit)), bins_(std::max<std::size_t>(2, bins)),
      max_val_(std::max(1e-6, max_val)) {}

SatelliteImage ClaheFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    const std::size_t w = input.width();
    const std::size_t h = input.height();
    const std::size_t tx = std::min(tiles_x_, w);
    const std::size_t ty = std::min(tiles_y_, h);

    SatelliteImage output(w, h, input.band_count());
    output.metadata() = input.metadata();

    for (std::size_t b = 0; b < input.band_count(); ++b) {
        // Construire les CDF limitees pour chaque tuile
        std::vector<std::vector<float>> cdfs(tx * ty, std::vector<float>(bins_, 0.0f));

        for (std::size_t jy = 0; jy < ty; ++jy) {
            const std::size_t y0 = (jy * h) / ty;
            const std::size_t y1 = ((jy + 1) * h) / ty;
            for (std::size_t jx = 0; jx < tx; ++jx) {
                const std::size_t x0 = (jx * w) / tx;
                const std::size_t x1 = ((jx + 1) * w) / tx;
                std::vector<std::size_t> hist(bins_, 0);
                std::size_t count = 0;

                for (std::size_t r = y0; r < y1; ++r) {
                    for (std::size_t c = x0; c < x1; ++c) {
                        const double norm =
                            clamp_val(static_cast<double>(input.at(b, r, c)) / max_val_, 0.0, 1.0);
                        const std::size_t bin = std::min(
                            bins_ - 1,
                            static_cast<std::size_t>(norm * static_cast<double>(bins_ - 1) + 0.5));
                        ++hist[bin];
                        ++count;
                    }
                }
                if (count == 0) continue;

                // Clip & redistribution
                const std::size_t clip = std::max<std::size_t>(
                    1, static_cast<std::size_t>(std::ceil(clip_limit_ * static_cast<double>(count) /
                                                          static_cast<double>(bins_))));
                std::size_t excess = 0;
                for (std::size_t& v : hist) {
                    if (v > clip) {
                        excess += (v - clip);
                        v = clip;
                    }
                }
                const std::size_t add_all = excess / bins_;
                const std::size_t rem = excess % bins_;
                for (std::size_t i = 0; i < bins_; ++i) {
                    hist[i] += add_all + (i < rem ? 1 : 0);
                }

                auto& cdf = cdfs[jy * tx + jx];
                std::size_t acc = 0;
                for (std::size_t i = 0; i < bins_; ++i) {
                    acc += hist[i];
                    cdf[i] =
                        static_cast<float>(static_cast<double>(acc) / static_cast<double>(count));
                }
            }
        }

        // Interpolation bilineaire entre les 4 tuiles voisines
        const double tile_w = static_cast<double>(w) / static_cast<double>(tx);
        const double tile_h = static_cast<double>(h) / static_cast<double>(ty);
        for (std::size_t r = 0; r < h; ++r) {
            const double fy = (static_cast<double>(r) + 0.5) / tile_h - 0.5;
            const int iy0 =
                std::clamp(static_cast<int>(std::floor(fy)), 0, static_cast<int>(ty) - 1);
            const int iy1 = std::min(iy0 + 1, static_cast<int>(ty) - 1);
            const double wy = clamp_val(fy - static_cast<double>(iy0), 0.0, 1.0);

            for (std::size_t c = 0; c < w; ++c) {
                const double fx = (static_cast<double>(c) + 0.5) / tile_w - 0.5;
                const int ix0 =
                    std::clamp(static_cast<int>(std::floor(fx)), 0, static_cast<int>(tx) - 1);
                const int ix1 = std::min(ix0 + 1, static_cast<int>(tx) - 1);
                const double wx = clamp_val(fx - static_cast<double>(ix0), 0.0, 1.0);

                const double norm =
                    clamp_val(static_cast<double>(input.at(b, r, c)) / max_val_, 0.0, 1.0);
                const std::size_t bin =
                    std::min(bins_ - 1,
                             static_cast<std::size_t>(norm * static_cast<double>(bins_ - 1) + 0.5));

                const double v00 =
                    cdfs[static_cast<std::size_t>(iy0) * tx + static_cast<std::size_t>(ix0)][bin];
                const double v10 =
                    cdfs[static_cast<std::size_t>(iy0) * tx + static_cast<std::size_t>(ix1)][bin];
                const double v01 =
                    cdfs[static_cast<std::size_t>(iy1) * tx + static_cast<std::size_t>(ix0)][bin];
                const double v11 =
                    cdfs[static_cast<std::size_t>(iy1) * tx + static_cast<std::size_t>(ix1)][bin];

                const double top = v00 * (1.0 - wx) + v10 * wx;
                const double bot = v01 * (1.0 - wx) + v11 * wx;
                const double val = top * (1.0 - wy) + bot * wy;
                output.at(b, r, c) = static_cast<float>(clamp_val(val, 0.0, 1.0) * max_val_);
            }
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// 9. Contraste adaptatif local (ACE)
// ---------------------------------------------------------------------------

AdaptiveContrastFilter::AdaptiveContrastFilter(std::size_t radius, double strength, double max_gain,
                                               double max_val)
    : radius_(std::max<std::size_t>(1, radius)), strength_(strength),
      max_gain_(std::max(1.0, max_gain)), max_val_(max_val) {}

SatelliteImage AdaptiveContrastFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    const std::size_t w = input.width();
    const std::size_t h = input.height();
    SatelliteImage output(w, h, input.band_count());
    output.metadata() = input.metadata();

    for (std::size_t b = 0; b < input.band_count(); ++b) {
        const auto global = input.compute_band_stats(b);
        const double global_std = std::max(global.stddev, 1.0);
        for (std::size_t r = 0; r < h; ++r) {
            const std::size_t r0 = (r > radius_) ? (r - radius_) : 0;
            const std::size_t r1 = std::min(h - 1, r + radius_);
            for (std::size_t c = 0; c < w; ++c) {
                const std::size_t c0 = (c > radius_) ? (c - radius_) : 0;
                const std::size_t c1 = std::min(w - 1, c + radius_);
                double sum = 0.0;
                double sq_sum = 0.0;
                std::size_t cnt = 0;
                for (std::size_t rr = r0; rr <= r1; ++rr) {
                    for (std::size_t cc = c0; cc <= c1; ++cc) {
                        const double v = static_cast<double>(input.at(b, rr, cc));
                        sum += v;
                        sq_sum += v * v;
                        ++cnt;
                    }
                }
                const double local_mean = sum / static_cast<double>(cnt);
                const double var =
                    std::max(0.0, sq_sum / static_cast<double>(cnt) - local_mean * local_mean);
                const double local_std = std::sqrt(var);
                const double gain =
                    std::min(max_gain_, strength_ * global_std / std::max(local_std, 1.0));
                const double enhanced =
                    local_mean + gain * (static_cast<double>(input.at(b, r, c)) - local_mean);
                output.at(b, r, c) = static_cast<float>(clamp_val(enhanced, 0.0, max_val_));
            }
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// 10. Nettete (Unsharp Mask)
// ---------------------------------------------------------------------------

SharpenFilter::SharpenFilter(double amount, double sigma, double max_val)
    : amount_(amount), sigma_(sigma), max_val_(max_val) {}

SatelliteImage SharpenFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    SatelliteImage output = input;
    const std::size_t w = input.width();
    const std::size_t h = input.height();
    const std::size_t n = w * h;
    for (std::size_t b = 0; b < input.band_count(); ++b) {
        const float* src = input.band_data(b);
        const auto blurred = convolve_gaussian_band(src, w, h, sigma_);
        float* dst = output.band_data(b);
        for (std::size_t i = 0; i < n; ++i) {
            const double val =
                static_cast<double>(src[i]) +
                amount_ * (static_cast<double>(src[i]) - static_cast<double>(blurred[i]));
            dst[i] = static_cast<float>(clamp_val(val, 0.0, max_val_));
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// 11. Reduction du bruit (Gaussien / Median / Bilateral)
// ---------------------------------------------------------------------------

DenoiseFilter::DenoiseFilter(Method method, std::size_t radius, double sigma_spatial,
                             double sigma_range, double max_val)
    : method_(method), radius_(std::max<std::size_t>(1, radius)),
      sigma_spatial_(std::max(0.1, sigma_spatial)), sigma_range_(std::max(0.1, sigma_range)),
      max_val_(max_val) {}

SatelliteImage DenoiseFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    const std::size_t w = input.width();
    const std::size_t h = input.height();
    SatelliteImage output(w, h, input.band_count());
    output.metadata() = input.metadata();

    for (std::size_t b = 0; b < input.band_count(); ++b) {
        const float* src = input.band_data(b);
        float* dst = output.band_data(b);

        if (method_ == Method::Gaussian) {
            const auto blurred = convolve_gaussian_band(src, w, h, sigma_spatial_);
            std::copy(blurred.begin(), blurred.end(), dst);
            continue;
        }

        if (method_ == Method::Median) {
            std::vector<float> window;
            window.reserve((2 * radius_ + 1) * (2 * radius_ + 1));
            for (std::size_t r = 0; r < h; ++r) {
                const std::size_t r0 = (r > radius_) ? (r - radius_) : 0;
                const std::size_t r1 = std::min(h - 1, r + radius_);
                for (std::size_t c = 0; c < w; ++c) {
                    const std::size_t c0 = (c > radius_) ? (c - radius_) : 0;
                    const std::size_t c1 = std::min(w - 1, c + radius_);
                    window.clear();
                    for (std::size_t rr = r0; rr <= r1; ++rr) {
                        for (std::size_t cc = c0; cc <= c1; ++cc) {
                            window.push_back(src[rr * w + cc]);
                        }
                    }
                    const std::size_t mid = window.size() / 2;
                    std::nth_element(window.begin(),
                                     window.begin() + static_cast<std::ptrdiff_t>(mid),
                                     window.end());
                    dst[r * w + c] = window[mid];
                }
            }
            continue;
        }

        // Bilateral
        const double inv_2s2 = 1.0 / (2.0 * sigma_spatial_ * sigma_spatial_);
        const double inv_2r2 = 1.0 / (2.0 * sigma_range_ * sigma_range_);
        for (std::size_t r = 0; r < h; ++r) {
            const std::size_t r0 = (r > radius_) ? (r - radius_) : 0;
            const std::size_t r1 = std::min(h - 1, r + radius_);
            for (std::size_t c = 0; c < w; ++c) {
                const std::size_t c0 = (c > radius_) ? (c - radius_) : 0;
                const std::size_t c1 = std::min(w - 1, c + radius_);
                const double center = static_cast<double>(src[r * w + c]);
                double wsum = 0.0;
                double vsum = 0.0;
                for (std::size_t rr = r0; rr <= r1; ++rr) {
                    const double dy = static_cast<double>(rr) - static_cast<double>(r);
                    for (std::size_t cc = c0; cc <= c1; ++cc) {
                        const double dx = static_cast<double>(cc) - static_cast<double>(c);
                        const double val = static_cast<double>(src[rr * w + cc]);
                        const double dv = val - center;
                        const double wt =
                            std::exp(-(dx * dx + dy * dy) * inv_2s2 - (dv * dv) * inv_2r2);
                        wsum += wt;
                        vsum += wt * val;
                    }
                }
                dst[r * w + c] =
                    static_cast<float>(clamp_val(vsum / std::max(wsum, 1e-12), 0.0, max_val_));
            }
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// 12. Normalisation spectrale
// ---------------------------------------------------------------------------

SpectralNormalizationFilter::SpectralNormalizationFilter(Mode mode, double target_min,
                                                         double target_max, double low_percentile,
                                                         double high_percentile)
    : mode_(mode), target_min_(target_min), target_max_(target_max),
      low_percentile_(low_percentile), high_percentile_(high_percentile) {}

SatelliteImage SpectralNormalizationFilter::apply(const SatelliteImage& input) const {
    if (input.empty()) return input;
    SatelliteImage output = input;
    const std::size_t n = input.pixel_count();
    const double target_span = target_max_ - target_min_;

    for (std::size_t b = 0; b < input.band_count(); ++b) {
        const float* src = input.band_data(b);
        float* dst = output.band_data(b);
        if (mode_ == Mode::ZScore) {
            const auto stats = input.compute_band_stats(b);
            const double sd = (stats.stddev < 1e-12) ? 1.0 : stats.stddev;
            for (std::size_t i = 0; i < n; ++i) {
                dst[i] = static_cast<float>((static_cast<double>(src[i]) - stats.mean) / sd);
            }
        } else {
            double lo = 0.0;
            double hi = 1.0;
            if (mode_ == Mode::MinMax) {
                const auto stats = input.compute_band_stats(b);
                lo = stats.min;
                hi = stats.max;
            } else {
                std::vector<float> vals(src, src + n);
                lo = compute_percentile(vals, low_percentile_);
                hi = compute_percentile(vals, high_percentile_);
            }
            const double span = (std::abs(hi - lo) < 1e-12) ? 1.0 : (hi - lo);
            for (std::size_t i = 0; i < n; ++i) {
                const double norm = clamp_val((static_cast<double>(src[i]) - lo) / span, 0.0, 1.0);
                dst[i] = static_cast<float>(target_min_ + norm * target_span);
            }
        }
    }
    output.metadata().units = (mode_ == Mode::ZScore) ? "zscore" : "normalized";
    return output;
}

// ---------------------------------------------------------------------------
// Registre de filtres par nom (ex: "gamma:1.6", "clahe:8,8,2.0", "sharpen:1.2,1.0")
// ---------------------------------------------------------------------------

std::unique_ptr<ImageFilter> create_filter_by_name(const std::string& spec) {
    const auto colon = spec.find(':');
    const std::string name = to_lower(colon == std::string::npos ? spec : spec.substr(0, colon));
    const std::string arg_str = (colon == std::string::npos) ? "" : spec.substr(colon + 1);
    const auto args = arg_str.empty() ? std::vector<std::string>{} : split(arg_str, ',');

    auto arg_d = [&args](std::size_t idx, double def) {
        return idx < args.size() ? std::stod(args[idx]) : def;
    };
    auto arg_sz = [&args](std::size_t idx, std::size_t def) {
        return idx < args.size() ? static_cast<std::size_t>(std::stoul(args[idx])) : def;
    };

    if (name == "linear_expansion" || name == "linear") {
        return std::make_unique<LinearExpansionFilter>(true);
    }
    if (name == "saturating_linear") {
        return std::make_unique<SaturatingLinearExpansionFilter>(arg_d(0, 2.0), arg_d(1, 98.0));
    }
    if (name == "logarithmic_expansion" || name == "log") {
        return std::make_unique<LogarithmicExpansionFilter>(arg_d(0, 1.0), arg_d(1, 1.0),
                                                            arg_d(2, 255.0), arg_d(3, 255.0));
    }
    if (name == "exponential_expansion" || name == "exp") {
        return std::make_unique<ExponentialExpansionFilter>(arg_d(0, 1.0), arg_d(1, 1.0),
                                                            arg_d(2, 255.0), arg_d(3, 255.0));
    }
    if (name == "piecewise_linear") {
        std::vector<std::pair<int, int>> pts;
        for (std::size_t i = 0; i + 1 < args.size(); i += 2) {
            pts.emplace_back(std::stoi(args[i]), std::stoi(args[i + 1]));
        }
        return std::make_unique<PiecewiseLinearExpansionFilter>(std::move(pts));
    }
    if (name == "gamma") {
        return std::make_unique<GammaCorrectionFilter>(arg_d(0, 1.4), arg_d(1, 255.0));
    }
    if (name == "hist_eq" || name == "equalize") {
        return std::make_unique<HistogramEqualizationFilter>(arg_sz(0, 256), arg_d(1, 255.0));
    }
    if (name == "clahe") {
        return std::make_unique<ClaheFilter>(arg_sz(0, 8), arg_sz(1, 8), arg_d(2, 2.0),
                                             arg_sz(3, 256), arg_d(4, 255.0));
    }
    if (name == "adaptive_contrast" || name == "ace") {
        return std::make_unique<AdaptiveContrastFilter>(arg_sz(0, 3), arg_d(1, 1.2), arg_d(2, 3.0),
                                                        arg_d(3, 255.0));
    }
    if (name == "sharpen" || name == "unsharp") {
        return std::make_unique<SharpenFilter>(arg_d(0, 1.0), arg_d(1, 1.0), arg_d(2, 255.0));
    }
    if (name == "denoise") {
        DenoiseFilter::Method m = DenoiseFilter::Method::Bilateral;
        std::size_t offset = 0;
        if (!args.empty()) {
            const std::string ms = to_lower(args[0]);
            if (ms == "gaussian") {
                m = DenoiseFilter::Method::Gaussian;
                offset = 1;
            } else if (ms == "median") {
                m = DenoiseFilter::Method::Median;
                offset = 1;
            } else if (ms == "bilateral") {
                m = DenoiseFilter::Method::Bilateral;
                offset = 1;
            }
        }
        return std::make_unique<DenoiseFilter>(m, arg_sz(offset, 1), arg_d(offset + 1, 1.5),
                                               arg_d(offset + 2, 20.0), arg_d(offset + 3, 255.0));
    }
    if (name == "spectral_norm" || name == "normalize") {
        SpectralNormalizationFilter::Mode m = SpectralNormalizationFilter::Mode::MinMax;
        std::size_t offset = 0;
        if (!args.empty()) {
            const std::string ms = to_lower(args[0]);
            if (ms == "minmax") {
                m = SpectralNormalizationFilter::Mode::MinMax;
                offset = 1;
            } else if (ms == "percentile") {
                m = SpectralNormalizationFilter::Mode::Percentile;
                offset = 1;
            } else if (ms == "zscore") {
                m = SpectralNormalizationFilter::Mode::ZScore;
                offset = 1;
            }
        }
        return std::make_unique<SpectralNormalizationFilter>(
            m, arg_d(offset, 0.0), arg_d(offset + 1, 255.0), arg_d(offset + 2, 2.0),
            arg_d(offset + 3, 98.0));
    }

    throw std::invalid_argument("Filtre inconnu : '" + spec + "'");
}

std::vector<std::string> list_available_filters() {
    return {"linear_expansion",
            "saturating_linear[:low_p,high_p]",
            "logarithmic_expansion[:x0,y0,x1,y1]",
            "exponential_expansion[:x0,y0,x1,y1]",
            "piecewise_linear:x0,y0,x1,y1,...",
            "gamma[:value,max_val]",
            "hist_eq[:bins,max_val]",
            "clahe[:tiles_x,tiles_y,clip_limit,bins,max_val]",
            "adaptive_contrast[:radius,strength,max_gain,max_val]",
            "sharpen[:amount,sigma,max_val]",
            "denoise[:gaussian|median|bilateral,radius,sigma_spatial,sigma_range,max_val]",
            "spectral_norm[:minmax|percentile|zscore,target_min,target_max,low_p,high_p]"};
}

} // namespace rmtsensing
