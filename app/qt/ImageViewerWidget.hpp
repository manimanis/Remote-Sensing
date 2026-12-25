#pragma once

#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QWidget>

namespace rmtsensing::gui {

/// Widget d'affichage interactif : zoom molette, pan souris, slider Avant/Apres et lecture de
/// pixel.
class ImageViewerWidget final : public QWidget {
    Q_OBJECT
  public:
    explicit ImageViewerWidget(QWidget* parent = nullptr);

    void setImages(const QImage& before, const QImage& after);
    void setSplitEnabled(bool enabled);
    void setSplitRatio(double ratio);
    void setKeepAspect(bool keep);
    void resetView();

    double zoomFactor() const noexcept { return zoom_; }
    bool isSplitEnabled() const noexcept { return split_enabled_; }
    double splitRatio() const noexcept { return split_ratio_; }

  signals:
    void pixelHovered(int col, int row, bool inside);

  protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

  private:
    QRectF targetRect() const;

    QImage before_img_;
    QImage after_img_;
    bool split_enabled_ = false;
    double split_ratio_ = 0.5;
    bool keep_aspect_ = true;

    double zoom_ = 1.0;
    QPointF pan_{0.0, 0.0};
    bool dragging_pan_ = false;
    bool dragging_split_ = false;
    QPoint last_mouse_pos_;
};

} // namespace rmtsensing::gui
