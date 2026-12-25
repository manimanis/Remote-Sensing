#include "rmtsensing/pipeline.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace rmtsensing {

namespace {

constexpr double kPi = 3.14159265358979323846;

std::string mode_to_string(CalibrationConfig::Mode mode) {
    switch (mode) {
    case CalibrationConfig::Mode::Radiance: return "radiance";
    case CalibrationConfig::Mode::ToaReflectance: return "toa_reflectance";
    default: return "none";
    }
}

std::string mode_to_string(AtmosphericCorrectionConfig::Mode mode) {
    switch (mode) {
    case AtmosphericCorrectionConfig::Mode::DarkObjectSubtraction: return "dos1";
    default: return "none";
    }
}

std::string compute_fnv64_hex(const std::vector<float>& data) {
    std::uint64_t hash = 14695981039346656037ULL;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(data.data());
    const std::size_t n = data.size() * sizeof(float);
    for (std::size_t i = 0; i < n; ++i) {
        hash ^= static_cast<std::uint64_t>(bytes[i]);
        hash *= 1099511628211ULL;
    }
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << hash;
    return oss.str();
}

std::optional<std::string> find_json_str(const std::string& content, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    auto pos = content.find(needle);
    if (pos == std::string::npos) return std::nullopt;
    pos = content.find(':', pos + needle.size());
    if (pos == std::string::npos) return std::nullopt;
    pos = content.find('"', pos + 1);
    if (pos == std::string::npos) return std::nullopt;
    const auto end = content.find('"', pos + 1);
    if (end == std::string::npos) return std::nullopt;
    return content.substr(pos + 1, end - pos - 1);
}

std::optional<double> find_json_num(const std::string& content, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    auto pos = content.find(needle);
    if (pos == std::string::npos) return std::nullopt;
    pos = content.find(':', pos + needle.size());
    if (pos == std::string::npos) return std::nullopt;
    ++pos;
    try {
        return std::stod(content.substr(pos));
    } catch (...) {
        return std::nullopt;
    }
}

std::vector<std::string> find_json_string_array(const std::string& content,
                                                const std::string& key) {
    std::vector<std::string> out;
    const std::string needle = "\"" + key + "\"";
    auto pos = content.find(needle);
    if (pos == std::string::npos) return out;
    pos = content.find('[', pos + needle.size());
    if (pos == std::string::npos) return out;
    const auto end = content.find(']', pos + 1);
    if (end == std::string::npos) return out;
    const std::string arr = content.substr(pos + 1, end - pos - 1);

    std::size_t cur = 0;
    while (cur < arr.size()) {
        const auto q1 = arr.find('"', cur);
        if (q1 == std::string::npos) break;
        const auto q2 = arr.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        out.push_back(arr.substr(q1 + 1, q2 - q1 - 1));
        cur = q2 + 1;
    }
    return out;
}

} // namespace

SatelliteImage apply_calibration(const SatelliteImage& input, const CalibrationConfig& cfg) {
    if (cfg.mode == CalibrationConfig::Mode::None || input.empty()) {
        return input;
    }

    SatelliteImage out = input;
    out.ensure_default_band_metadata();
    const std::size_t n = out.pixel_count();
    const double sun_elev_rad =
        std::clamp(out.metadata().sun_elevation_deg, 5.0, 90.0) * kPi / 180.0;
    const double sin_sun = std::sin(sun_elev_rad);
    const double d2 = out.metadata().earth_sun_distance_au * out.metadata().earth_sun_distance_au;

    for (std::size_t b = 0; b < out.band_count(); ++b) {
        const auto& bm = out.metadata().bands[b];
        float* ptr = out.band_data(b);
        for (std::size_t i = 0; i < n; ++i) {
            const double rad =
                bm.radiometric_gain * static_cast<double>(ptr[i]) + bm.radiometric_offset;
            if (cfg.mode == CalibrationConfig::Mode::Radiance) {
                ptr[i] = static_cast<float>(std::max(0.0, rad));
            } else {
                double rho = 0.0;
                if (bm.solar_irradiance > 0.0) {
                    rho = (rad * kPi * d2) / (bm.solar_irradiance * sin_sun);
                } else {
                    rho =
                        bm.reflectance_scale * static_cast<double>(ptr[i]) + bm.reflectance_offset;
                }
                if (cfg.clamp_unit_range) {
                    rho = std::clamp(rho, 0.0, 1.0);
                }
                ptr[i] = static_cast<float>(rho);
            }
        }
    }

    out.metadata().units =
        (cfg.mode == CalibrationConfig::Mode::Radiance) ? "radiance" : "reflectance";
    return out;
}

SatelliteImage apply_atmospheric_correction(const SatelliteImage& input,
                                            const AtmosphericCorrectionConfig& cfg) {
    if (cfg.mode == AtmosphericCorrectionConfig::Mode::None || input.empty()) {
        return input;
    }

    SatelliteImage out = input;
    const std::size_t n = out.pixel_count();
    for (std::size_t b = 0; b < out.band_count(); ++b) {
        float* ptr = out.band_data(b);
        std::vector<float> vals(ptr, ptr + n);
        const double p = std::clamp(cfg.dark_percentile, 0.0, 100.0) / 100.0;
        const std::size_t idx =
            static_cast<std::size_t>(std::lround(p * static_cast<double>(n - 1)));
        std::nth_element(vals.begin(), vals.begin() + static_cast<std::ptrdiff_t>(idx), vals.end());
        const double haze = static_cast<double>(vals[idx]);

        for (std::size_t i = 0; i < n; ++i) {
            const double corrected = static_cast<double>(ptr[i]) - haze + cfg.target_floor;
            ptr[i] = static_cast<float>(std::max(cfg.target_floor, corrected));
        }
    }
    return out;
}

ProcessingPipeline& ProcessingPipeline::set_calibration(const CalibrationConfig& cfg) {
    calibration_ = cfg;
    return *this;
}

ProcessingPipeline&
ProcessingPipeline::set_atmospheric_correction(const AtmosphericCorrectionConfig& cfg) {
    atmospheric_ = cfg;
    return *this;
}

ProcessingPipeline& ProcessingPipeline::add_filter(std::unique_ptr<ImageFilter> filter) {
    if (filter) {
        filter_names_.push_back(filter->name());
        filters_.push_back(std::move(filter));
    }
    return *this;
}

ProcessingPipeline& ProcessingPipeline::add_filter_spec(const std::string& spec) {
    auto f = create_filter_by_name(spec);
    filter_names_.push_back(spec);
    filters_.push_back(std::move(f));
    return *this;
}

ProcessingPipeline& ProcessingPipeline::clear_filters() {
    filters_.clear();
    filter_names_.clear();
    return *this;
}

SatelliteImage ProcessingPipeline::run(const SatelliteImage& input, PipelineReport* report) const {
    const auto t0 = std::chrono::steady_clock::now();

    if (report) {
        report->width = input.width();
        report->height = input.height();
        report->band_count = input.band_count();
        report->calibration_mode = mode_to_string(calibration_.mode);
        report->atmospheric_mode = mode_to_string(atmospheric_.mode);
        report->applied_filters = filter_names_;
        report->input_means.clear();
        for (std::size_t b = 0; b < input.band_count(); ++b) {
            report->input_means.push_back(input.compute_band_stats(b).mean);
        }
    }

    // 1. Calibration radiometrique
    SatelliteImage current = apply_calibration(input, calibration_);
    // 2. Correction atmospherique
    current = apply_atmospheric_correction(current, atmospheric_);
    // 3. Chaine de filtres
    for (const auto& f : filters_) {
        current = f->apply(current);
    }

    const auto t1 = std::chrono::steady_clock::now();
    if (report) {
        report->output_means.clear();
        for (std::size_t b = 0; b < current.band_count(); ++b) {
            report->output_means.push_back(current.compute_band_stats(b).mean);
        }
        report->elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        report->output_checksum_fnv64 = compute_fnv64_hex(current.raw_data());
    }
    return current;
}

PipelineReport ProcessingPipeline::execute(const PipelineConfig& config) const {
    SatelliteImage input = load_image(config.input_path);

    ProcessingPipeline effective;
    effective.set_calibration(config.calibration);
    effective.set_atmospheric_correction(config.atmospheric);
    for (const auto& spec : config.filter_specs) {
        effective.add_filter_spec(spec);
    }

    PipelineReport report;
    report.input_path = config.input_path;
    report.output_path = config.output_path;

    SatelliteImage result = effective.run(input, &report);

    if (config.rescale_output_to_8bit) {
        SpectralNormalizationFilter norm(SpectralNormalizationFilter::Mode::MinMax, 0.0, 255.0);
        result = norm.apply(result);
    }

    save_image(result, config.output_path, config.output_format, true);

    if (config.write_manifest) {
        save_report_json(report, config.output_path + ".pipeline.json");
    }
    return report;
}

PipelineConfig ProcessingPipeline::load_config_json(const std::string& json_path) {
    std::ifstream in(json_path);
    if (!in) throw std::runtime_error("Impossible d'ouvrir la config pipeline : " + json_path);
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string c = ss.str();

    PipelineConfig cfg;
    if (auto v = find_json_str(c, "input")) cfg.input_path = *v;
    if (auto v = find_json_str(c, "output")) cfg.output_path = *v;
    if (auto v = find_json_str(c, "calibration")) {
        if (*v == "radiance")
            cfg.calibration.mode = CalibrationConfig::Mode::Radiance;
        else if (*v == "toa_reflectance")
            cfg.calibration.mode = CalibrationConfig::Mode::ToaReflectance;
    }
    if (auto v = find_json_str(c, "atmospheric")) {
        if (*v == "dos1")
            cfg.atmospheric.mode = AtmosphericCorrectionConfig::Mode::DarkObjectSubtraction;
    }
    if (auto v = find_json_num(c, "dark_percentile")) cfg.atmospheric.dark_percentile = *v;
    cfg.filter_specs = find_json_string_array(c, "filters");
    return cfg;
}

void ProcessingPipeline::save_report_json(const PipelineReport& r, const std::string& json_path) {
    std::ofstream out(json_path);
    if (!out) throw std::runtime_error("Impossible d'ecrire le rapport pipeline : " + json_path);
    out << std::setprecision(8);
    out << "{\n";
    out << "  \"pipeline_version\": \"" << r.pipeline_version << "\",\n";
    out << "  \"input_path\": \"" << r.input_path << "\",\n";
    out << "  \"output_path\": \"" << r.output_path << "\",\n";
    out << "  \"width\": " << r.width << ",\n";
    out << "  \"height\": " << r.height << ",\n";
    out << "  \"band_count\": " << r.band_count << ",\n";
    out << "  \"calibration_mode\": \"" << r.calibration_mode << "\",\n";
    out << "  \"atmospheric_mode\": \"" << r.atmospheric_mode << "\",\n";
    out << "  \"elapsed_ms\": " << r.elapsed_ms << ",\n";
    out << "  \"output_checksum_fnv64\": \"" << r.output_checksum_fnv64 << "\",\n";
    out << "  \"applied_filters\": [";
    for (std::size_t i = 0; i < r.applied_filters.size(); ++i) {
        out << "\"" << r.applied_filters[i] << "\""
            << (i + 1 < r.applied_filters.size() ? ", " : "");
    }
    out << "],\n";
    out << "  \"input_means\": [";
    for (std::size_t i = 0; i < r.input_means.size(); ++i) {
        out << r.input_means[i] << (i + 1 < r.input_means.size() ? ", " : "");
    }
    out << "],\n";
    out << "  \"output_means\": [";
    for (std::size_t i = 0; i < r.output_means.size(); ++i) {
        out << r.output_means[i] << (i + 1 < r.output_means.size() ? ", " : "");
    }
    out << "]\n";
    out << "}\n";
}

} // namespace rmtsensing
