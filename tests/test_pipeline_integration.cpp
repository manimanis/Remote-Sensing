#include <gtest/gtest.h>

#include "rmtsensing/io.hpp"
#include "rmtsensing/pipeline.hpp"

#include <filesystem>

using namespace rmtsensing;
namespace fs = std::filesystem;

namespace {

SatelliteImage make_fixed_test_scene() {
    SatelliteImage img(32, 32, 3);
    img.metadata().sensor = "Sentinel-2A-Synthetic";
    img.metadata().acquisition_date = "2026-06-15T10:30:00Z";
    img.metadata().sun_elevation_deg = 52.0;
    img.metadata().projection = ProjectionInfo::utm(31, true);
    img.metadata().transform = {500000.0, 4800000.0, 10.0, -10.0, 0.0, 0.0};
    for (std::size_t r = 0; r < 32; ++r) {
        for (std::size_t c = 0; c < 32; ++c) {
            img.at(0, r, c) = static_cast<float>(30 + ((r * 5 + c * 3) % 140));
            img.at(1, r, c) = static_cast<float>(40 + ((r * 3 + c * 6) % 150));
            img.at(2, r, c) = static_cast<float>(25 + ((r * 4 + c * 4) % 130));
        }
    }
    return img;
}

} // namespace

TEST(PipelineIntegration, ReproducibleChecksumAcrossRuns) {
    const auto src = make_fixed_test_scene();
    ProcessingPipeline pipe;
    CalibrationConfig cal;
    cal.mode = CalibrationConfig::Mode::ToaReflectance;
    AtmosphericCorrectionConfig atm;
    atm.mode = AtmosphericCorrectionConfig::Mode::DarkObjectSubtraction;
    atm.dark_percentile = 2.0;

    pipe.set_calibration(cal)
        .set_atmospheric_correction(atm)
        .add_filter_spec("spectral_norm:minmax,0,255")
        .add_filter_spec("clahe:4,4,2.0")
        .add_filter_spec("sharpen:0.6,1.0");

    PipelineReport r1, r2;
    const auto out1 = pipe.run(src, &r1);
    const auto out2 = pipe.run(src, &r2);

    EXPECT_EQ(r1.output_checksum_fnv64, r2.output_checksum_fnv64);
    const auto cmp = compare_images(out1, out2);
    EXPECT_NEAR(cmp.mae, 0.0, 1e-6);
    EXPECT_NEAR(cmp.ssim, 1.0, 1e-6);
}

TEST(PipelineIntegration, BmpAndMetadataRoundTrip) {
    const fs::path tmp_dir = fs::temp_directory_path() / "rmtsensing_test_io";
    fs::create_directories(tmp_dir);
    const fs::path bmp_path = tmp_dir / "scene.bmp";

    const auto src = make_fixed_test_scene();
    save_image(src, bmp_path.string(), ImageFormat::BMP, true);
    const auto loaded = load_image(bmp_path.string());

    ASSERT_TRUE(loaded.same_geometry(src));
    EXPECT_EQ(loaded.metadata().projection.epsg_code, 32631);
    EXPECT_NEAR(loaded.metadata().transform.origin_x, 500000.0, 1e-6);

    const auto cmp = compare_images(src, loaded);
    EXPECT_NEAR(cmp.mae, 0.0, 1e-4);
    EXPECT_NEAR(cmp.ssim, 1.0, 1e-5);

    fs::remove_all(tmp_dir);
}

#ifdef RMT_HAS_LIBTIFF
TEST(PipelineIntegration, GeoTiffRoundTrip) {
    const fs::path tmp_dir = fs::temp_directory_path() / "rmtsensing_test_geotiff";
    fs::create_directories(tmp_dir);
    const fs::path tif_path = tmp_dir / "scene.tif";

    const auto src = make_fixed_test_scene();
    save_image(src, tif_path.string(), ImageFormat::GeoTIFF, true);
    const auto loaded = load_image(tif_path.string());

    ASSERT_TRUE(loaded.same_geometry(src));
    EXPECT_EQ(loaded.metadata().projection.epsg_code, 32631);
    const auto cmp = compare_images(src, loaded);
    EXPECT_NEAR(cmp.mae, 0.0, 1e-4);
    EXPECT_NEAR(cmp.ssim, 1.0, 1e-5);

    fs::remove_all(tmp_dir);
}
#endif
