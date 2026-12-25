#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace rmtsensing {

/// Identifiant de bande spectrale standard.
enum class BandType {
    Unknown,
    CoastalAerosol,
    Blue,
    Green,
    Red,
    RedEdge,
    NIR,
    SWIR1,
    SWIR2,
    Thermal,
    Panchromatic,
    Alpha
};

/// Conversion lisible du type de bande.
std::string to_string(BandType type);

/// Description d'une bande spectrale et de ses parametres de calibration.
struct BandMetadata {
    std::string name;
    BandType type = BandType::Unknown;
    double center_wavelength_nm = 0.0;
    double bandwidth_nm = 0.0;
    double radiometric_gain = 1.0;     ///< Gain pour DN -> radiance
    double radiometric_offset = 0.0;   ///< Offset pour DN -> radiance
    double solar_irradiance = 0.0;     ///< E_SUN (W/m^2/um) pour TOA reflectance
    double reflectance_scale = 1.0;    ///< Facteur direct DN -> reflectance
    double reflectance_offset = 0.0;   ///< Offset direct DN -> reflectance
    std::optional<double> nodata;
};

/// Systeme de projection / reference spatiale (CRS).
struct ProjectionInfo {
    int epsg_code = 0;                 ///< ex: 4326 (WGS84), 32631 (UTM 31N)
    std::string crs_name;              ///< ex: "WGS 84 / UTM zone 31N"
    std::string authority = "EPSG";
    std::string wkt;                   ///< Representation WKT optionnelle
    std::string proj_string;           ///< Chaine PROJ optionnelle

    bool is_valid() const noexcept { return epsg_code > 0 || !wkt.empty() || !proj_string.empty(); }
    static ProjectionInfo wgs84();
    static ProjectionInfo utm(int zone, bool northern_hemisphere = true);
};

/// Transformation affine geographique (compatible GeoTIFF / GDAL).
/// x_geo = origin_x + col * pixel_size_x + row * rotation_x
/// y_geo = origin_y + col * rotation_y   + row * pixel_size_y
struct GeoTransform {
    double origin_x = 0.0;
    double origin_y = 0.0;
    double pixel_size_x = 1.0;
    double pixel_size_y = -1.0;
    double rotation_x = 0.0;
    double rotation_y = 0.0;

    std::pair<double, double> pixel_to_geo(double col, double row) const noexcept;
    std::pair<double, double> geo_to_pixel(double geo_x, double geo_y) const noexcept;
    bool is_identity() const noexcept;
};

/// Boite englobante geographique.
struct BoundingBox {
    double min_x = 0.0;
    double min_y = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
};

/// Metadonnees completes d'une scene satellite.
struct GeoMetadata {
    std::string sensor;                ///< ex: "Sentinel-2A", "Landsat-8", "Synthetic"
    std::string acquisition_date;      ///< ISO-8601 ex: "2026-06-15T10:30:00Z"
    std::string product_id;
    std::string source_path;
    double sun_elevation_deg = 45.0;
    double cloud_cover_percent = 0.0;
    double earth_sun_distance_au = 1.0;
    ProjectionInfo projection;
    GeoTransform transform;
    std::vector<BandMetadata> bands;
    std::optional<double> nodata;
    std::string units = "DN";          ///< "DN", "radiance", "reflectance", "normalized"

    BoundingBox bounds(std::size_t width, std::size_t height) const noexcept;
    bool has_geo_reference() const noexcept {
        return projection.is_valid() || !transform.is_identity();
    }
};

/// Image multibande en virgule flottante (planare par bande : band * W * H + row * W + col).
/// Permet de traiter sans perte des images satellite 8-bit, 16-bit, uint32 ou float32.
class SatelliteImage {
public:
    SatelliteImage() = default;
    SatelliteImage(std::size_t width, std::size_t height, std::size_t num_bands,
                   float fill_value = 0.0f);

    std::size_t width() const noexcept { return width_; }
    std::size_t height() const noexcept { return height_; }
    std::size_t band_count() const noexcept { return bands_; }
    std::size_t pixel_count() const noexcept { return width_ * height_; }
    bool empty() const noexcept { return width_ == 0 || height_ == 0 || bands_ == 0; }

    float& at(std::size_t band, std::size_t row, std::size_t col);
    float at(std::size_t band, std::size_t row, std::size_t col) const;

    float* band_data(std::size_t band);
    const float* band_data(std::size_t band) const;

    std::vector<float>& raw_data() noexcept { return data_; }
    const std::vector<float>& raw_data() const noexcept { return data_; }

    GeoMetadata& metadata() noexcept { return metadata_; }
    const GeoMetadata& metadata() const noexcept { return metadata_; }

    /// Extrait une bande unique comme image 1-bande (preserve les metadonnees de la bande).
    SatelliteImage extract_band(std::size_t band) const;

    /// Cree une image RGB 8-bit entrelacee (R, G, B) bornee a [min_val, max_val].
    std::vector<std::uint8_t> to_rgb8(float min_val = 0.0f, float max_val = 255.0f) const;

    /// Cree une image multibande a partir de donnees RGB 8-bit entrelacees.
    static SatelliteImage from_rgb8(const std::uint8_t* rgb, std::size_t width, std::size_t height);

    /// Cree une image en niveaux de gris 8-bit.
    static SatelliteImage from_gray8(const std::uint8_t* gray, std::size_t width, std::size_t height);

    /// Retourne min / max / moyenne / ecart-type d'une bande.
    struct BandStats {
        double min = 0.0;
        double max = 0.0;
        double mean = 0.0;
        double stddev = 0.0;
        std::size_t valid_count = 0;
    };
    BandStats compute_band_stats(std::size_t band) const;

    /// Calcule l'histogramme (256 classes par defaut) et l'histogramme cumule d'une bande.
    struct Histogram {
        std::vector<std::size_t> counts;
        std::vector<std::size_t> cumulative;
        double min_value = 0.0;
        double max_value = 255.0;
    };
    Histogram compute_histogram(std::size_t band, std::size_t bins = 256,
                                double min_val = 0.0, double max_val = 255.0) const;

    /// Cree les metadonnees par defaut pour une image RGB (3 bandes) ou niveaux de gris.
    void ensure_default_band_metadata();

    /// Retourne true si les dimensions et nombre de bandes sont identiques.
    bool same_geometry(const SatelliteImage& other) const noexcept {
        return width_ == other.width_ && height_ == other.height_ && bands_ == other.bands_;
    }

private:
    std::size_t width_ = 0;
    std::size_t height_ = 0;
    std::size_t bands_ = 0;
    std::vector<float> data_;
    GeoMetadata metadata_;
};

/// Metriques de comparaison visuelle / numerique entre deux images.
struct ImageComparisonMetrics {
    double mae = 0.0;   ///< Mean Absolute Error
    double mse = 0.0;   ///< Mean Squared Error
    double psnr = 0.0;  ///< Peak Signal-to-Noise Ratio (dB)
    double max_diff = 0.0;
    double ssim = 1.0;  ///< Structural Similarity Index moyen sur les bandes
};

ImageComparisonMetrics compare_images(const SatelliteImage& reference,
                                      const SatelliteImage& candidate,
                                      double peak_value = 255.0);

} // namespace rmtsensing
