#include <gtest/gtest.h>

#include "rmtsensing/filters.hpp"

#include <cmath>

using namespace rmtsensing;

namespace {

SatelliteImage make_gradient_scene(std::size_t w = 32, std::size_t h = 32) {
    SatelliteImage img(w, h, 3);
    for (std::size_t r = 0; r < h; ++r) {
        for (std::size_t c = 0; c < w; ++c) {
            const float gx = static_cast<float>(c) / static_cast<float>(w - 1);
            const float gy = static_cast<float>(r) / static_cast<float>(h - 1);
            img.at(0, r, c) = 40.0f + 100.0f * gx;
            img.at(1, r, c) = 30.0f + 90.0f * gy;
            img.at(2, r, c) = 50.0f + 80.0f * 0.5f * (gx + gy);
        }
    }
    return img;
}

} // namespace

TEST(Filters, LegacyLinearExpansionStretchesRange) {
    const auto src = make_gradient_scene();
    LinearExpansionFilter f(true);
    const auto out = f.apply(src);
    const auto s = out.compute_band_stats(0);
    EXPECT_NEAR(s.min, 0.0, 1.0);
    EXPECT_NEAR(s.max, 255.0, 1.0);
}

TEST(Filters, LegacyLogExpAndPiecewiseWork) {
    const auto src = make_gradient_scene();
    const auto log_out = LogarithmicExpansionFilter(1, 1, 255, 255).apply(src);
    const auto exp_out = ExponentialExpansionFilter(1, 1, 255, 255).apply(src);
    const auto pw_out =
        PiecewiseLinearExpansionFilter({{0, 0}, {80, 120}, {180, 200}, {255, 255}}).apply(src);
    EXPECT_GT(log_out.compute_band_stats(0).mean, src.compute_band_stats(0).mean);
    EXPECT_LE(exp_out.compute_band_stats(0).mean, src.compute_band_stats(0).mean);
    EXPECT_TRUE(pw_out.same_geometry(src));
}

TEST(Filters, GammaCorrectionBrightensWhenAboveOne) {
    const auto src = make_gradient_scene();
    const auto out = GammaCorrectionFilter(2.0, 255.0).apply(src);
    EXPECT_GT(out.compute_band_stats(0).mean, src.compute_band_stats(0).mean);
    EXPECT_THROW(GammaCorrectionFilter(0.0), std::invalid_argument);
}

TEST(Filters, HistogramEqualizationAndClaheIncreaseContrast) {
    const auto src = make_gradient_scene(32, 32);
    const auto eq = HistogramEqualizationFilter(256, 255.0).apply(src);
    const auto clahe = ClaheFilter(2, 2, 3.0, 64, 255.0).apply(src);

    EXPECT_GT(eq.compute_band_stats(0).stddev, src.compute_band_stats(0).stddev);
    EXPECT_GT(clahe.compute_band_stats(0).stddev, src.compute_band_stats(0).stddev);
}

TEST(Filters, AdaptiveContrastAndSharpenPreserveGeometryAndBounds) {
    const auto src = make_gradient_scene(24, 24);
    const auto ace = AdaptiveContrastFilter(2, 1.3, 3.0, 255.0).apply(src);
    const auto sharp = SharpenFilter(1.2, 1.0, 255.0).apply(src);

    ASSERT_TRUE(ace.same_geometry(src));
    ASSERT_TRUE(sharp.same_geometry(src));
    EXPECT_GE(ace.compute_band_stats(0).min, 0.0);
    EXPECT_LE(ace.compute_band_stats(0).max, 255.0);
    EXPECT_GE(sharp.compute_band_stats(0).min, 0.0);
    EXPECT_LE(sharp.compute_band_stats(0).max, 255.0);
}

TEST(Filters, DenoiseReducesImpulseNoise) {
    auto clean = make_gradient_scene(24, 24);
    auto noisy = clean;
    noisy.at(0, 6, 6) = 255.0f;
    noisy.at(0, 12, 12) = 0.0f;
    noisy.at(0, 18, 18) = 255.0f;

    const auto denoised = DenoiseFilter(DenoiseFilter::Method::Median, 1).apply(noisy);
    const auto m_noisy = compare_images(clean, noisy);
    const auto m_clean = compare_images(clean, denoised);
    EXPECT_LT(m_clean.mae, m_noisy.mae);
}

TEST(Filters, SpectralNormalizationModes) {
    const auto src = make_gradient_scene(20, 20);
    const auto mm =
        SpectralNormalizationFilter(SpectralNormalizationFilter::Mode::MinMax, 0.0, 1.0).apply(src);
    const auto sm = mm.compute_band_stats(0);
    EXPECT_NEAR(sm.min, 0.0, 1e-4);
    EXPECT_NEAR(sm.max, 1.0, 1e-4);

    const auto zs =
        SpectralNormalizationFilter(SpectralNormalizationFilter::Mode::ZScore).apply(src);
    const auto sz = zs.compute_band_stats(0);
    EXPECT_NEAR(sz.mean, 0.0, 1e-4);
    EXPECT_NEAR(sz.stddev, 1.0, 1e-4);
}
