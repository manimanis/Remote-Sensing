#include "HistogramWidget.hpp"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace rmtsensing::gui {

HistogramWidget::HistogramWidget(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(180);
    setAutoFillBackground(true);
}

void HistogramWidget::setImage(const SatelliteImage& image) {
    if (image.empty()) {
        has_data_ = false;
        update();
        return;
    }
    const auto s0 = image.compute_band_stats(0);
    const double lo = 0.0;
    const double hi = std::max(1.0, s0.max <= 1.5 ? 1.0 : 255.0);
    hist_r_ = image.compute_histogram(0, 256, lo, hi);
    hist_g_ = image.band_count() > 1 ? image.compute_histogram(1, 256, lo, hi) : hist_r_;
    hist_b_ = image.band_count() > 2 ? image.compute_histogram(2, 256, lo, hi) : hist_r_;
    has_data_ = true;
    update();
}

void HistogramWidget::setShowCumulative(bool show) {
    show_cumulative_ = show;
    update();
}

void HistogramWidget::setChannelMask(bool red, bool green, bool blue) {
    show_r_ = red;
    show_g_ = green;
    show_b_ = blue;
    update();
}

void HistogramWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor(24, 28, 34));

    const QRect plot = rect().adjusted(36, 16, -12, -24);
    p.setPen(QColor(70, 80, 95));
    p.drawRect(plot);

    // Quadrillage discret
    for (int i = 1; i < 4; ++i) {
        const int x = plot.left() + (plot.width() * i) / 4;
        const int y = plot.top() + (plot.height() * i) / 4;
        p.drawLine(x, plot.top(), x, plot.bottom());
        p.drawLine(plot.left(), y, plot.right(), y);
    }

    if (!has_data_) {
        p.setPen(QColor(170, 180, 195));
        p.drawText(plot, Qt::AlignCenter, tr("Chargez une image pour afficher son histogramme"));
        return;
    }

    auto draw_channel = [&](const SatelliteImage::Histogram& h, const QColor& color) {
        const auto& series = show_cumulative_ ? h.cumulative : h.counts;
        const auto max_it = std::max_element(series.begin(), series.end());
        const double max_v =
            (max_it != series.end() && *max_it > 0) ? static_cast<double>(*max_it) : 1.0;

        QPainterPath path;
        for (std::size_t i = 0; i < series.size(); ++i) {
            const double tx = static_cast<double>(i) / static_cast<double>(series.size() - 1);
            const double ty = static_cast<double>(series[i]) / max_v;
            const double px = plot.left() + tx * plot.width();
            const double py = plot.bottom() - ty * plot.height();
            if (i == 0)
                path.moveTo(px, py);
            else
                path.lineTo(px, py);
        }
        p.setPen(QPen(color, 1.5));
        p.drawPath(path);
    };

    if (show_r_) draw_channel(hist_r_, QColor(235, 87, 87));
    if (show_g_) draw_channel(hist_g_, QColor(39, 174, 96));
    if (show_b_) draw_channel(hist_b_, QColor(47, 128, 237));

    p.setPen(QColor(190, 200, 210));
    p.drawText(plot.left(), rect().bottom() - 6, "0");
    p.drawText(plot.right() - 24, rect().bottom() - 6, "255");
}

} // namespace rmtsensing::gui
