#include <gtest/gtest.h>

#include "rmtsensing/spectral_indices.hpp"

using namespace rmtsensing;

TEST(SpectralIndices, NdviVegetationAndWater) {
    // 4 bandes : Red(0), Green(1), Blue(2), NIR(3)
    SatelliteImage img(2, 1, 4);
    // Pixel vegetation : Red=20, NIR=80 -> NDVI = (80 - 20) / (80 + 20) = 0.6
    img.at(0, 0, 0) = 20.0f;
    img.at(1, 0, 0) = 40.0f;
    img.at(2, 0, 0) = 15.0f;
    img.at(3, 0, 0) = 80.0f;
    // Pixel eau : Red=30, NIR=10 -> NDVI = (10 - 30) / (10 + 30) = -0.5
    img.at(0, 0, 1) = 30.0f;
    img.at(1, 0, 1) = 50.0f;
    img.at(2, 0, 1) = 70.0f;
    img.at(3, 0, 1) = 10.0f;

    const auto ndvi = compute_ndvi(img, 0, 3);
    EXPECT_NEAR(ndvi.at(0, 0, 0), 0.6f, 1e-4);
    EXPECT_NEAR(ndvi.at(0, 0, 1), -0.5f, 1e-4);

    const auto color = colorize_index(ndvi, SpectralIndexType::NDVI);
    EXPECT_EQ(color.band_count(), std::size_t{3});
    EXPECT_GT(color.at(1, 0, 0), color.at(0, 0, 0)); // vegetation plus verte
    EXPECT_GT(color.at(2, 0, 1), color.at(0, 0, 1)); // eau plus bleue
}

TEST(SpectralIndices, NdwiAndNbrBounds) {
    SatelliteImage img(2, 2, 4, 50.0f);
    img.at(1, 0, 0) = 90.0f; // Green
    img.at(3, 0, 0) = 10.0f; // NIR

    const auto ndwi = compute_ndwi(img, 1, 3);
    EXPECT_NEAR(ndwi.at(0, 0, 0), 0.8f, 1e-4);

    const auto nbr = compute_nbr(img, 3, 0);
    EXPECT_GE(nbr.compute_band_stats(0).min, -1.0);
    EXPECT_LE(nbr.compute_band_stats(0).max, 1.0);
}

TEST(SpectralIndices, FalseColorComposition) {
    SatelliteImage img(4, 4, 4);
    for (std::size_t b = 0; b < 4; ++b) {
        for (std::size_t r = 0; r < 4; ++r) {
            for (std::size_t c = 0; c < 4; ++c) {
                img.at(b, r, c) = static_cast<float>(b * 50);
            }
        }
    }
    const auto fc = compose_false_color(img, 3, 0, 1);
    EXPECT_EQ(fc.band_count(), std::size_t{3});
    EXPECT_NEAR(fc.at(0, 0, 0), 150.0f, 1e-6);
    EXPECT_NEAR(fc.at(1, 0, 0), 0.0f, 1e-6);
    EXPECT_NEAR(fc.at(2, 0, 0), 50.0f, 1e-6);
}
