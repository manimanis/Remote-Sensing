#pragma once

#include "rmtsensing/satellite_data.hpp"

#include <QWidget>

namespace rmtsensing::gui {

/// Widget d'affichage d'histogramme RGB et cumule (remplace PictureHistogrammeView MFC).
class HistogramWidget final : public QWidget {
    Q_OBJECT
  public:
    explicit HistogramWidget(QWidget* parent = nullptr);

    void setImage(const SatelliteImage& image);
    void setShowCumulative(bool show);
    void setChannelMask(bool red, bool green, bool blue);

  protected:
    void paintEvent(QPaintEvent* event) override;

  private:
    SatelliteImage::Histogram hist_r_;
    SatelliteImage::Histogram hist_g_;
    SatelliteImage::Histogram hist_b_;
    bool has_data_ = false;
    bool show_cumulative_ = false;
    bool show_r_ = true;
    bool show_g_ = true;
    bool show_b_ = true;
};

} // namespace rmtsensing::gui
