#include "rmtsensing/filters.hpp"
#include "rmtsensing/io.hpp"
#include "rmtsensing/pipeline.hpp"
#include "rmtsensing/satellite_data.hpp"
#include "rmtsensing/spectral_indices.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

void print_usage() {
    std::cout
        << "Remote-Sensing CLI v2.0.0 - Traitement par lots d'images satellite\n\n"
        << "Usage:\n"
        << "  rmtsensing_cli --list-filters\n"
        << "  rmtsensing_cli --info <image>\n"
        << "  rmtsensing_cli --compare <ref> <candidate>\n"
        << "  rmtsensing_cli --config <pipeline.json>\n"
        << "  rmtsensing_cli --input <file|dir> --output <file|dir> [options]\n\n"
        << "Options:\n"
        << "  --calibration <none|radiance|toa_reflectance>  Etape de calibration radiometrique\n"
        << "  --atmospheric <none|dos1>                      Correction atmospherique\n"
        << "  --dark-percentile <p>                          Percentile sombre DOS1 (defaut: 1.0)\n"
        << "  --filter <spec>                                Ajoute un filtre (repetable)\n"
        << "  --rescale-8bit                                 Etire le resultat vers [0, 255]\n"
        << "  --no-manifest                                  N'ecrit pas le rapport "
           ".pipeline.json\n"
        << "  --split-rgb                                    Exporte aussi les composantes R/G/B\n"
        << "  --index <ndvi|ndwi|nbr>                        Calcule un indice spectral\n"
        << "  --colorize                                     Colore la carte d'indice en RGB\n"
        << "  --ext <.tif|.bmp|.ppm>                         Extension de sortie pour le mode "
           "batch\n";
}

bool is_supported_image(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return ext == ".bmp" || ext == ".ppm" || ext == ".pgm" || ext == ".tif" || ext == ".tiff" ||
           ext == ".geotiff";
}

int cmd_info(const std::string& path) {
    const auto img = rmtsensing::load_image(path);
    const auto& m = img.metadata();
    const auto bbox = m.bounds(img.width(), img.height());
    std::cout << "Fichier    : " << path << "\n"
              << "Dimensions : " << img.width() << " x " << img.height() << " (" << img.band_count()
              << " bandes)\n"
              << "Capteur    : " << (m.sensor.empty() ? "inconnu" : m.sensor) << "\n"
              << "Unites     : " << m.units << "\n"
              << "CRS        : "
              << (m.projection.is_valid()
                      ? (m.projection.authority + ":" + std::to_string(m.projection.epsg_code) +
                         " (" + m.projection.crs_name + ")")
                      : "non defini")
              << "\n"
              << "Emprise    : [" << bbox.min_x << ", " << bbox.min_y << "] -> [" << bbox.max_x
              << ", " << bbox.max_y << "]\n";
    for (std::size_t b = 0; b < img.band_count(); ++b) {
        const auto s = img.compute_band_stats(b);
        const std::string name =
            (b < m.bands.size()) ? m.bands[b].name : ("Band_" + std::to_string(b + 1));
        std::cout << "  Bande " << b << " (" << name << ") : min=" << s.min << " max=" << s.max
                  << " mean=" << s.mean << " std=" << s.stddev << "\n";
    }
    return 0;
}

int cmd_compare(const std::string& ref_path, const std::string& cand_path) {
    const auto ref = rmtsensing::load_image(ref_path);
    const auto cand = rmtsensing::load_image(cand_path);
    const auto metrics = rmtsensing::compare_images(ref, cand);
    std::cout << "Comparaison visuelle :\n"
              << "  MAE      : " << metrics.mae << "\n"
              << "  MSE      : " << metrics.mse << "\n"
              << "  PSNR     : " << metrics.psnr << " dB\n"
              << "  SSIM     : " << metrics.ssim << "\n"
              << "  MaxDiff  : " << metrics.max_diff << "\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    rmtsensing::PipelineConfig cfg;
    std::string config_path;
    std::string info_path;
    std::string cmp_ref, cmp_cand;
    std::string batch_ext;
    std::string index_name;
    bool list_filters = false;
    bool split_rgb = false;
    bool colorize = false;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            auto next = [&]() -> std::string {
                if (i + 1 >= argc) throw std::invalid_argument("Valeur manquante apres " + arg);
                return argv[++i];
            };

            if (arg == "--help" || arg == "-h") {
                print_usage();
                return 0;
            } else if (arg == "--list-filters") {
                list_filters = true;
            } else if (arg == "--info") {
                info_path = next();
            } else if (arg == "--compare") {
                cmp_ref = next();
                cmp_cand = next();
            } else if (arg == "--config") {
                config_path = next();
            } else if (arg == "--input" || arg == "-i") {
                cfg.input_path = next();
            } else if (arg == "--output" || arg == "-o") {
                cfg.output_path = next();
            } else if (arg == "--filter" || arg == "-f") {
                cfg.filter_specs.push_back(next());
            } else if (arg == "--calibration") {
                const std::string m = next();
                if (m == "radiance")
                    cfg.calibration.mode = rmtsensing::CalibrationConfig::Mode::Radiance;
                else if (m == "toa_reflectance")
                    cfg.calibration.mode = rmtsensing::CalibrationConfig::Mode::ToaReflectance;
                else if (m == "none")
                    cfg.calibration.mode = rmtsensing::CalibrationConfig::Mode::None;
                else
                    throw std::invalid_argument("Mode de calibration inconnu : " + m);
            } else if (arg == "--atmospheric") {
                const std::string m = next();
                if (m == "dos1")
                    cfg.atmospheric.mode =
                        rmtsensing::AtmosphericCorrectionConfig::Mode::DarkObjectSubtraction;
                else if (m == "none")
                    cfg.atmospheric.mode = rmtsensing::AtmosphericCorrectionConfig::Mode::None;
                else
                    throw std::invalid_argument("Mode atmospherique inconnu : " + m);
            } else if (arg == "--dark-percentile") {
                cfg.atmospheric.dark_percentile = std::stod(next());
            } else if (arg == "--rescale-8bit") {
                cfg.rescale_output_to_8bit = true;
            } else if (arg == "--no-manifest") {
                cfg.write_manifest = false;
            } else if (arg == "--split-rgb") {
                split_rgb = true;
            } else if (arg == "--index") {
                index_name = next();
            } else if (arg == "--colorize") {
                colorize = true;
            } else if (arg == "--ext") {
                batch_ext = next();
            } else {
                throw std::invalid_argument("Option inconnue : " + arg);
            }
        }

        if (list_filters) {
            std::cout << "Filtres disponibles :\n";
            for (const auto& f : rmtsensing::list_available_filters()) {
                std::cout << "  - " << f << "\n";
            }
            return 0;
        }
        if (!info_path.empty()) return cmd_info(info_path);
        if (!cmp_ref.empty() && !cmp_cand.empty()) return cmd_compare(cmp_ref, cmp_cand);

        if (!config_path.empty()) {
            cfg = rmtsensing::ProcessingPipeline::load_config_json(config_path);
        }

        if (cfg.input_path.empty() || cfg.output_path.empty()) {
            throw std::invalid_argument("Les options --input et --output sont requises.");
        }

        if (!index_name.empty()) {
            const auto src = rmtsensing::load_image(cfg.input_path);
            rmtsensing::SatelliteImage idx_img;
            rmtsensing::SpectralIndexType idx_type = rmtsensing::SpectralIndexType::NDVI;
            if (index_name == "ndvi") {
                const int r = rmtsensing::find_band_by_type(src, rmtsensing::BandType::Red);
                const int n = rmtsensing::find_band_by_type(src, rmtsensing::BandType::NIR);
                const std::size_t rb = (r >= 0) ? static_cast<std::size_t>(r) : 0;
                const std::size_t nb = (n >= 0) ? static_cast<std::size_t>(n)
                                                : std::min<std::size_t>(src.band_count() - 1, 1);
                idx_img = rmtsensing::compute_ndvi(src, rb, nb);
                idx_type = rmtsensing::SpectralIndexType::NDVI;
            } else if (index_name == "ndwi") {
                const int g = rmtsensing::find_band_by_type(src, rmtsensing::BandType::Green);
                const int n = rmtsensing::find_band_by_type(src, rmtsensing::BandType::NIR);
                const std::size_t gb = (g >= 0) ? static_cast<std::size_t>(g)
                                                : std::min<std::size_t>(1, src.band_count() - 1);
                const std::size_t nb = (n >= 0) ? static_cast<std::size_t>(n)
                                                : std::min<std::size_t>(2, src.band_count() - 1);
                idx_img = rmtsensing::compute_ndwi(src, gb, nb);
                idx_type = rmtsensing::SpectralIndexType::NDWI;
            } else if (index_name == "nbr") {
                const int n = rmtsensing::find_band_by_type(src, rmtsensing::BandType::NIR);
                const int s = rmtsensing::find_band_by_type(src, rmtsensing::BandType::SWIR2);
                const std::size_t nb = (n >= 0) ? static_cast<std::size_t>(n)
                                                : std::min<std::size_t>(1, src.band_count() - 1);
                const std::size_t sb = (s >= 0) ? static_cast<std::size_t>(s) : 0;
                idx_img = rmtsensing::compute_nbr(src, nb, sb);
                idx_type = rmtsensing::SpectralIndexType::NBR;
            } else {
                throw std::invalid_argument("Indice spectral inconnu : " + index_name);
            }
            const auto to_save = colorize ? rmtsensing::colorize_index(idx_img, idx_type) : idx_img;
            rmtsensing::save_image(to_save, cfg.output_path, cfg.output_format, true);
            const auto stats = idx_img.compute_band_stats(0);
            std::cout << "[OK] Indice " << index_name << " -> " << cfg.output_path
                      << " (min=" << stats.min << ", max=" << stats.max << ", mean=" << stats.mean
                      << ")\n";
            return 0;
        }

        const rmtsensing::ProcessingPipeline pipeline;
        const fs::path in_path(cfg.input_path);
        const fs::path out_path(cfg.output_path);

        if (fs::is_directory(in_path)) {
            fs::create_directories(out_path);
            std::size_t processed = 0;
            for (const auto& entry : fs::directory_iterator(in_path)) {
                if (!entry.is_regular_file() || !is_supported_image(entry.path())) continue;
                rmtsensing::PipelineConfig item = cfg;
                item.input_path = entry.path().string();
                const std::string ext =
                    batch_ext.empty() ? entry.path().extension().string() : batch_ext;
                item.output_path =
                    (out_path / (entry.path().stem().string() + "_processed" + ext)).string();
                const auto report = pipeline.execute(item);
                std::cout << "[OK] " << entry.path().filename().string() << " -> "
                          << fs::path(item.output_path).filename().string() << " ("
                          << report.elapsed_ms << " ms, fnv64=" << report.output_checksum_fnv64
                          << ")\n";
                ++processed;
            }
            std::cout << "Traitement par lots termine : " << processed << " image(s).\n";
            return 0;
        }

        const auto report = pipeline.execute(cfg);
        std::cout << "[OK] " << report.input_path << " -> " << report.output_path << " ("
                  << report.elapsed_ms << " ms, fnv64=" << report.output_checksum_fnv64 << ")\n";

        if (split_rgb) {
            const auto out_img = rmtsensing::load_image(cfg.output_path);
            const std::array<std::string, 3> suffixes = {"_R", "_G", "_B"};
            const std::size_t nb = std::min<std::size_t>(3, out_img.band_count());
            for (std::size_t b = 0; b < nb; ++b) {
                const auto band_img = out_img.extract_band(b);
                const fs::path bp =
                    out_path.parent_path() / (out_path.stem().string() + suffixes[b] + ".pgm");
                rmtsensing::save_image(band_img, bp.string(), rmtsensing::ImageFormat::PGM, false);
                std::cout << "  [RGB] " << bp.string() << "\n";
            }
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[ERREUR] " << ex.what() << "\n";
        return 2;
    }
}
