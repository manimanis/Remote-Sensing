#pragma once

#include "rmtsensing/filters.hpp"
#include "rmtsensing/io.hpp"
#include "rmtsensing/satellite_data.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rmtsensing {

/// Etape de calibration radiometrique : DN -> radiance ou reflectance TOA.
struct CalibrationConfig {
    enum class Mode {
        None,
        Radiance,      ///< L = gain * DN + offset
        ToaReflectance ///< rho = (gain * DN + offset) * pi * d^2 / (ESUN * sin(sun_elev))
    };
    Mode mode = Mode::None;
    bool clamp_unit_range = true;
};

/// Etape de correction atmospherique.
struct AtmosphericCorrectionConfig {
    enum class Mode {
        None,
        DarkObjectSubtraction ///< DOS1 : soustrait le percentile bas (haze) par bande
    };
    Mode mode = Mode::None;
    double dark_percentile = 1.0;
    double target_floor = 0.0;
};

/// Parametres complets d'un pipeline reproductible :
/// chargement -> calibration -> correction atmospherique -> filtrage -> export.
struct PipelineConfig {
    std::string input_path;
    std::string output_path;
    ImageFormat output_format = ImageFormat::Auto;
    CalibrationConfig calibration;
    AtmosphericCorrectionConfig atmospheric;
    std::vector<std::string> filter_specs;
    bool write_manifest = true;
    bool rescale_output_to_8bit = false;
    std::string seed_label = "deterministic";
};

/// Rapport d'execution reproductible d'un pipeline.
struct PipelineReport {
    std::string pipeline_version = "2.0.0";
    std::string input_path;
    std::string output_path;
    std::size_t width = 0;
    std::size_t height = 0;
    std::size_t band_count = 0;
    std::string calibration_mode;
    std::string atmospheric_mode;
    std::vector<std::string> applied_filters;
    std::vector<double> input_means;
    std::vector<double> output_means;
    double elapsed_ms = 0.0;
    std::string output_checksum_fnv64;
};

/// Applique la calibration radiometrique.
SatelliteImage apply_calibration(const SatelliteImage& input, const CalibrationConfig& cfg);

/// Applique la correction atmospherique.
SatelliteImage apply_atmospheric_correction(const SatelliteImage& input,
                                            const AtmosphericCorrectionConfig& cfg);

/// Pipeline complet reproductible.
class ProcessingPipeline {
  public:
    ProcessingPipeline() = default;

    ProcessingPipeline& set_calibration(const CalibrationConfig& cfg);
    ProcessingPipeline& set_atmospheric_correction(const AtmosphericCorrectionConfig& cfg);
    ProcessingPipeline& add_filter(std::unique_ptr<ImageFilter> filter);
    ProcessingPipeline& add_filter_spec(const std::string& spec);
    ProcessingPipeline& clear_filters();

    /// Execute les etapes calibration -> correction atmospherique -> filtres sur une image en
    /// memoire.
    SatelliteImage run(const SatelliteImage& input, PipelineReport* report = nullptr) const;

    /// Execute le pipeline complet : chargement -> traitement -> export (+ manifeste JSON).
    PipelineReport execute(const PipelineConfig& config) const;

    /// Charge une configuration depuis un fichier JSON simple.
    static PipelineConfig load_config_json(const std::string& json_path);

    /// Sauvegarde un rapport d'execution en JSON pour reproductibilite.
    static void save_report_json(const PipelineReport& report, const std::string& json_path);

  private:
    CalibrationConfig calibration_;
    AtmosphericCorrectionConfig atmospheric_;
    std::vector<std::unique_ptr<ImageFilter>> filters_;
    std::vector<std::string> filter_names_;
};

} // namespace rmtsensing
