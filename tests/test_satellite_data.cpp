#include <gtest/gtest.h>

#include "rmtsensing/satellite_data.hpp"

using namespace rmtsensing;

TEST(SatelliteData, GeoTransformRoundTrip) {
    GeoTransform tr;
    tr.origin_x = 500000.0;
    tr.origin_y = 4800000.0;
    tr.pixel_size_x = 10.0;
    tr.pixel_size_y = -10.0;

    const auto geo = tr.pixel_to_geo(25.0, 40.0);
    EXPECT_NEAR(geo.first, 500250.0, 1e-6);
    EXPECT_NEAR(geo.second, 4799600.0, 1e-6);

    const auto px = tr.geo_to_pixel(geo.first, geo.second);
    EXPECT_NEAR(px.first, 25.0, 1e-6);
    EXPECT_NEAR(px.second, 40.0, 1e-6);
}

TEST(SatelliteData, ProjectionUtmAndWgs84) {
    const auto wgs = ProjectionInfo::wgs84();
    EXPECT_EQ(wgs.epsg_code, 4326);
    EXPECT_TRUE(wgs.is_valid());

    const auto utm31n = ProjectionInfo::utm(31, true);
    EXPECT_EQ(utm31n.epsg_code, 32631);
    EXPECT_TRUE(utm31n.is_valid());

    EXPECT_THROW(ProjectionInfo::utm(0, true), std::invalid_argument);
}

TEST(SatelliteData, StatsHistogramAndBandExtraction) {
    SatelliteImage img(4, 4, 3);
    for (std::size_t r = 0; r < 4; ++r) {
        for (std::size_t c = 0; c < 4; ++c) {
            img.at(0, r, c) = static_cast<float>((r * 4 + c) * 10);
            img.at(1, r, c) = 100.0f;
            img.at(2, r, c) = 200.0f;
        }
    }

    const auto s0 = img.compute_band_stats(0);
    EXPECT_NEAR(s0.min, 0.0, 1e-6);
    EXPECT_NEAR(s0.max, 150.0, 1e-6);
    EXPECT_NEAR(s0.mean, 75.0, 1e-6);

    const auto h0 = img.compute_histogram(0, 256, 0.0, 255.0);
    EXPECT_EQ(h0.cumulative.back(), std::size_t{16});

    const auto red = img.extract_band(0);
    EXPECT_EQ(red.band_count(), std::size_t{1});
    EXPECT_NEAR(red.at(0, 3, 3), 150.0f, 1e-6);
}

TEST(SatelliteData, CompareImagesMetrics) {
    SatelliteImage a(8, 8, 3, 120.0f);
    SatelliteImage b = a;
    const auto identical = compare_images(a, b);
    EXPECT_NEAR(identical.mae, 0.0, 1e-9);
    EXPECT_NEAR(identical.ssim, 1.0, 1e-6);

    b.at(0, 0, 0) = 130.0f;
    const auto diff = compare_images(a, b);
    EXPECT_GT(diff.mae, 0.0);
    EXPECT_GT(diff.psnr, 20.0);
    EXPECT_LT(diff.max_diff, 11.0);
}
