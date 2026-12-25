#include "rmtsensing/io.hpp"
#include "rmtsensing/pipeline.hpp"
#include "rmtsensing/satellite_data.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>

using namespace rmtsensing;
namespace fs = std::filesystem;

int main() {
    fs::create_directories("data");
    fs::create_directories("docs/images");

    const std::size_t w = 256;
    const std::size_t h = 256;
    SatelliteImage scene(w, h, 3);
    scene.metadata().sensor = "Sentinel-2A-Synthetic";
    scene.metadata().acquisition_date = "2026-06-21T10:15:00Z";
    scene.metadata().product_id = "S2A_SYNTH_FOREST_FIRE_20260621";
    scene.metadata().sun_elevation_deg = 54.0;
    scene.metadata().projection = ProjectionInfo::utm(31, true);
    scene.metadata().transform = {512000.0, 4815000.0, 10.0, -10.0, 0.0, 0.0};

    // Scene satellite synthetique faible contraste avec voile atmospherique (foret + riviere +
    // foyer d'incendie)
    for (std::size_t r = 0; r < h; ++r) {
        for (std::size_t c = 0; c < w; ++c) {
            const double x = static_cast<double>(c) / static_cast<double>(w);
            const double y = static_cast<double>(r) / static_cast<double>(h);
            const double river = std::abs(y - (0.52 + 0.14 * std::sin(x * 6.28318)));
            const double dx_fire = x - 0.72;
            const double dy_fire = y - 0.28;
            const double fire_dist = std::sqrt(dx_fire * dx_fire + dy_fire * dy_fire);
            const double canopy = 12.0 * std::sin(x * 29.0) * std::cos(y * 23.0);

            // Base foret sombre + voile atmospherique (+38 DN)
            double red = 58.0 + canopy * 0.4;
            double green = 82.0 + canopy * 0.7;
            double blue = 66.0 + canopy * 0.3;

            if (river < 0.045) {
                red = 42.0;
                green = 56.0;
                blue = 95.0;
            }
            if (fire_dist < 0.10) {
                const double t = 1.0 - fire_dist / 0.10;
                red += 95.0 * t;
                green += 35.0 * t;
                blue -= 10.0 * t;
            }

            // Bruit capteur deterministe
            const double noise = static_cast<double>(((r * 131 + c * 97) % 11) - 5) * 1.1;
            scene.at(0, r, c) = static_cast<float>(std::clamp(red + noise, 0.0, 255.0));
            scene.at(1, r, c) = static_cast<float>(std::clamp(green + noise, 0.0, 255.0));
            scene.at(2, r, c) = static_cast<float>(std::clamp(blue + noise, 0.0, 255.0));
        }
    }

    const std::string raw_bmp = "data/sample_forest_raw.bmp";
    save_image(scene, raw_bmp, ImageFormat::BMP, true);

#ifdef RMT_HAS_LIBTIFF
    const std::string raw_tif = "data/sample_forest_raw.tif";
    save_image(scene, raw_tif, ImageFormat::GeoTIFF, true);
#endif

    // Pipeline complet : chargement -> DOS1 -> denoise -> CLAHE -> sharpen -> export
    ProcessingPipeline pipeline;
    AtmosphericCorrectionConfig atm;
    atm.mode = AtmosphericCorrectionConfig::Mode::DarkObjectSubtraction;
    atm.dark_percentile = 1.0;

    pipeline.set_atmospheric_correction(atm)
        .add_filter_spec("denoise:bilateral,1,1.2,15")
        .add_filter_spec("spectral_norm:minmax,0,255")
        .add_filter_spec("clahe:8,8,2.2")
        .add_filter_spec("sharpen:0.7,1.0");

    PipelineReport report;
    const auto processed = pipeline.run(scene, &report);
    save_image(processed, "data/sample_forest_processed.bmp", ImageFormat::BMP, true);
    ProcessingPipeline::save_report_json(report, "data/sample_forest_processed.pipeline.json");

#ifdef RMT_HAS_LIBTIFF
    save_image(processed, "data/sample_forest_processed.tif", ImageFormat::GeoTIFF, true);
#endif

    // Sauvegarde d'une capture cote a cote Avant / Apres (512 x 256)
    save_image(scene, "docs/images/before_forest.bmp", ImageFormat::BMP, false);
    save_image(processed, "docs/images/after_forest.bmp", ImageFormat::BMP, false);

    SatelliteImage side_by_side(w * 2, h, 3);
    for (std::size_t b = 0; b < 3; ++b) {
        for (std::size_t r = 0; r < h; ++r) {
            for (std::size_t c = 0; c < w; ++c) {
                side_by_side.at(b, r, c) = scene.at(b, r, c);
                side_by_side.at(b, r, c + w) = processed.at(b, r, c);
            }
        }
    }
    save_image(side_by_side, "docs/images/comparison_before_after.bmp", ImageFormat::BMP, false);

    const auto cmp = compare_images(scene, processed);
    std::cout << "Jeu de donnees genere dans data/ et docs/images/\n"
              << "  Checksum FNV64 : " << report.output_checksum_fnv64 << "\n"
              << "  PSNR avant/apres : " << cmp.psnr << " dB | SSIM : " << cmp.ssim << "\n";
    return 0;
}
