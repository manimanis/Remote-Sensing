#pragma once

#include "rmtsensing/satellite_data.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace rmtsensing {

/// Interface de base pour tout filtre d'image independant de l'interface graphique.
class ImageFilter {
  public:
    virtual ~ImageFilter() = default;
    virtual std::string name() const = 0;
    virtual std::string description() const = 0;
    virtual SatelliteImage apply(const SatelliteImage& input) const = 0;
};

/// Table de correspondance (LUT) 8-bit preservant l'architecture historique CLookUpTables.
using LookUpTable = std::array<std::uint8_t, 256>;

/// Applique une LUT par bande (ou une LUT commune si equal_channels == true).
SatelliteImage apply_lut(const SatelliteImage& input, const std::vector<LookUpTable>& luts,
                         bool equal_channels = false);

// ---------------------------------------------------------------------------
// Filtres historiques (migres depuis C++ MFC sans perte de fonctionnalite)
// ---------------------------------------------------------------------------

/// Expansion lineaire entre deux points (x0, y0) et (x1, y1), ou auto min/max par bande.
class LinearExpansionFilter final : public ImageFilter {
  public:
    struct ControlPoints {
        int x0 = 0, y0 = 0;
        int x1 = 255, y1 = 255;
    };

    explicit LinearExpansionFilter(bool auto_range = true,
                                   std::vector<ControlPoints> per_band = {});

    std::string name() const override { return "linear_expansion"; }
    std::string description() const override {
        return "Expansion lineaire du contraste (legacy MFC)";
    }
    SatelliteImage apply(const SatelliteImage& input) const override;

    static LookUpTable build_lut(const ControlPoints& pts);

  private:
    bool auto_range_ = true;
    std::vector<ControlPoints> per_band_;
};

/// Expansion lineaire avec saturation (percentiles bas/haut).
class SaturatingLinearExpansionFilter final : public ImageFilter {
  public:
    explicit SaturatingLinearExpansionFilter(double low_percentile = 2.0,
                                             double high_percentile = 98.0);

    std::string name() const override { return "saturating_linear"; }
    std::string description() const override {
        return "Expansion lineaire avec saturation par percentiles (legacy MFC)";
    }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    double low_percentile_;
    double high_percentile_;
};

/// Expansion logarithmique (rehaussement des basses luminances).
class LogarithmicExpansionFilter final : public ImageFilter {
  public:
    explicit LogarithmicExpansionFilter(double x0 = 1.0, double y0 = 1.0, double x1 = 255.0,
                                        double y1 = 255.0);

    std::string name() const override { return "logarithmic_expansion"; }
    std::string description() const override { return "Expansion logarithmique (legacy MFC)"; }
    SatelliteImage apply(const SatelliteImage& input) const override;

    static LookUpTable build_lut(double x0, double y0, double x1, double y1);

  private:
    double x0_, y0_, x1_, y1_;
};

/// Expansion exponentielle (rehaussement des hautes luminances).
class ExponentialExpansionFilter final : public ImageFilter {
  public:
    explicit ExponentialExpansionFilter(double x0 = 1.0, double y0 = 1.0, double x1 = 255.0,
                                        double y1 = 255.0);

    std::string name() const override { return "exponential_expansion"; }
    std::string description() const override { return "Expansion exponentielle (legacy MFC)"; }
    SatelliteImage apply(const SatelliteImage& input) const override;

    static LookUpTable build_lut(double x0, double y0, double x1, double y1);

  private:
    double x0_, y0_, x1_, y1_;
};

/// Expansion lineaire segmentee (multi-points).
class PiecewiseLinearExpansionFilter final : public ImageFilter {
  public:
    explicit PiecewiseLinearExpansionFilter(std::vector<std::pair<int, int>> points);

    std::string name() const override { return "piecewise_linear"; }
    std::string description() const override { return "Expansion lineaire segmentee (legacy MFC)"; }
    SatelliteImage apply(const SatelliteImage& input) const override;

    static LookUpTable build_lut(const std::vector<std::pair<int, int>>& points);

  private:
    std::vector<std::pair<int, int>> points_;
};

// ---------------------------------------------------------------------------
// Filtres modernes pour la teledetection
// ---------------------------------------------------------------------------

/// Correction gamma : out = max_val * (in / max_val)^(1 / gamma)
class GammaCorrectionFilter final : public ImageFilter {
  public:
    explicit GammaCorrectionFilter(double gamma = 1.0, double max_val = 255.0);

    std::string name() const override { return "gamma"; }
    std::string description() const override { return "Correction gamma parametrable"; }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    double gamma_;
    double max_val_;
};

/// Egalisation globale d'histogramme par bande.
class HistogramEqualizationFilter final : public ImageFilter {
  public:
    explicit HistogramEqualizationFilter(std::size_t bins = 256, double max_val = 255.0);

    std::string name() const override { return "hist_eq"; }
    std::string description() const override { return "Egalisation globale d'histogramme"; }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    std::size_t bins_;
    double max_val_;
};

/// CLAHE (Contrast Limited Adaptive Histogram Equalization).
class ClaheFilter final : public ImageFilter {
  public:
    ClaheFilter(std::size_t tiles_x = 8, std::size_t tiles_y = 8, double clip_limit = 2.0,
                std::size_t bins = 256, double max_val = 255.0);

    std::string name() const override { return "clahe"; }
    std::string description() const override {
        return "CLAHE (egalisation adaptative limitee en contraste)";
    }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    std::size_t tiles_x_;
    std::size_t tiles_y_;
    double clip_limit_;
    std::size_t bins_;
    double max_val_;
};

/// Contraste adaptatif local (ACE : Adaptive Contrast Enhancement base sur moyenne/ecart-type
/// locaux).
class AdaptiveContrastFilter final : public ImageFilter {
  public:
    explicit AdaptiveContrastFilter(std::size_t radius = 3, double strength = 1.2,
                                    double max_gain = 3.0, double max_val = 255.0);

    std::string name() const override { return "adaptive_contrast"; }
    std::string description() const override {
        return "Contraste adaptatif local (moyenne/ecart-type)";
    }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    std::size_t radius_;
    double strength_;
    double max_gain_;
    double max_val_;
};

/// Amelioration de netteté par masque flou (Unsharp Mask).
class SharpenFilter final : public ImageFilter {
  public:
    explicit SharpenFilter(double amount = 1.0, double sigma = 1.0, double max_val = 255.0);

    std::string name() const override { return "sharpen"; }
    std::string description() const override { return "Nettete par masque flou (Unsharp Mask)"; }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    double amount_;
    double sigma_;
    double max_val_;
};

/// Reduction du bruit (gaussien, median ou bilateral).
class DenoiseFilter final : public ImageFilter {
  public:
    enum class Method { Gaussian, Median, Bilateral };

    explicit DenoiseFilter(Method method = Method::Bilateral, std::size_t radius = 1,
                           double sigma_spatial = 1.5, double sigma_range = 20.0,
                           double max_val = 255.0);

    std::string name() const override { return "denoise"; }
    std::string description() const override {
        return "Reduction du bruit (gaussien, median ou bilateral)";
    }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    Method method_;
    std::size_t radius_;
    double sigma_spatial_;
    double sigma_range_;
    double max_val_;
};

/// Normalisation spectrale par bande ou globale.
class SpectralNormalizationFilter final : public ImageFilter {
  public:
    enum class Mode {
        MinMax,     ///< [min, max] -> [target_min, target_max]
        Percentile, ///< [p_low, p_high] -> [target_min, target_max]
        ZScore      ///< (x - mean) / stddev, puis recadre dans [target_min, target_max] si demande
    };

    explicit SpectralNormalizationFilter(Mode mode = Mode::MinMax, double target_min = 0.0,
                                         double target_max = 1.0, double low_percentile = 2.0,
                                         double high_percentile = 98.0);

    std::string name() const override { return "spectral_norm"; }
    std::string description() const override {
        return "Normalisation spectrale (min-max, percentile, z-score)";
    }
    SatelliteImage apply(const SatelliteImage& input) const override;

  private:
    Mode mode_;
    double target_min_;
    double target_max_;
    double low_percentile_;
    double high_percentile_;
};

/// Registre utilitaire pour creer un filtre depuis son nom (CLI, JSON pipeline, UI).
std::unique_ptr<ImageFilter> create_filter_by_name(const std::string& spec);
std::vector<std::string> list_available_filters();

} // namespace rmtsensing
