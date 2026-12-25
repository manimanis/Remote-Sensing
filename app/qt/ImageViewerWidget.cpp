#include "ImageViewerWidget.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace rmtsensing::gui {

ImageViewerWidget::ImageViewerWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(480, 360);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

void ImageViewerWidget::setImages(const QImage& before, const QImage& after) {
    before_img_ = before;
    after_img_ = after;
    update();
}

void ImageViewerWidget::setSplitEnabled(bool enabled) {
    split_enabled_ = enabled;
    update();
}

void ImageViewerWidget::setSplitRatio(double ratio) {
    split_ratio_ = std::clamp(ratio, 0.0, 1.0);
    update();
}

void ImageViewerWidget::setKeepAspect(bool keep) {
    keep_aspect_ = keep;
    update();
}

void ImageViewerWidget::resetView() {
    zoom_ = 1.0;
    pan_ = QPointF(0.0, 0.0);
    update();
}

QRectF ImageViewerWidget::targetRect() const {
    const QImage& ref = after_img_.isNull() ? before_img_ : after_img_;
    if (ref.isNull()) return QRectF();

    const QSizeF widget_sz = size();
    QSizeF base_sz = ref.size();
    if (keep_aspect_) {
        base_sz.scale(widget_sz, Qt::KeepAspectRatio);
    } else {
        base_sz = widget_sz;
    }

    const QSizeF scaled = base_sz * zoom_;
    const qreal left = (widget_sz.width() - scaled.width()) * 0.5 + pan_.x();
    const qreal top = (widget_sz.height() - scaled.height()) * 0.5 + pan_.y();
    return QRectF(left, top, scaled.width(), scaled.height());
}

void ImageViewerWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, zoom_ < 2.0);
    p.fillRect(rect(), QColor(22, 26, 32));

    if (after_img_.isNull() && before_img_.isNull()) {
        p.setPen(QColor(184, 194, 204));
        p.drawText(rect(), Qt::AlignCenter,
                   tr("Ouvrez une image satellite (GeoTIFF, BMP, PPM, PGM)"));
        return;
    }

    const QRectF dst = targetRect();
    const QImage& show_after = after_img_.isNull() ? before_img_ : after_img_;
    const QImage& show_before = before_img_.isNull() ? show_after : before_img_;

    if (!split_enabled_) {
        p.drawImage(dst, show_after);
        return;
    }

    // Mode Avant / Apres scinde
    const qreal split_x = dst.left() + dst.width() * split_ratio_;

    p.save();
    p.setClipRect(QRectF(dst.left(), dst.top(), split_x - dst.left(), dst.height()));
    p.drawImage(dst, show_before);
    p.restore();

    p.save();
    p.setClipRect(QRectF(split_x, dst.top(), dst.right() - split_x, dst.height()));
    p.drawImage(dst, show_after);
    p.restore();

    // Ligne verticale de separation + poignee
    p.setPen(QPen(QColor(255, 255, 255, 220), 2));
    p.drawLine(QPointF(split_x, dst.top()), QPointF(split_x, dst.bottom()));

    const qreal cy = dst.center().y();
    p.setBrush(QColor(30, 144, 255));
    p.setPen(QPen(Qt::white, 1.5));
    p.drawEllipse(QPointF(split_x, cy), 9, 9);

    // Badges "Avant" / "Apres"
    p.setFont(QFont("Sans", 9, QFont::Bold));
    p.fillRect(QRectF(dst.left() + 8, dst.top() + 8, 52, 20), QColor(0, 0, 0, 150));
    p.setPen(Qt::white);
    p.drawText(QRectF(dst.left() + 8, dst.top() + 8, 52, 20), Qt::AlignCenter, tr("Avant"));

    p.fillRect(QRectF(dst.right() - 60, dst.top() + 8, 52, 20), QColor(0, 0, 0, 150));
    p.drawText(QRectF(dst.right() - 60, dst.top() + 8, 52, 20), Qt::AlignCenter, tr("Apres"));
}

void ImageViewerWidget::wheelEvent(QWheelEvent* event) {
    if (after_img_.isNull() && before_img_.isNull()) return;
    const double delta = event->angleDelta().y() > 0 ? 1.15 : (1.0 / 1.15);
    const double next_zoom = std::clamp(zoom_ * delta, 0.2, 20.0);

    // Zoom centre autour du curseur
    const QPointF cursor = event->position();
    const QPointF center(width() * 0.5, height() * 0.5);
    const QPointF rel = cursor - center - pan_;
    pan_ -= rel * (next_zoom / zoom_ - 1.0);
    zoom_ = next_zoom;
    update();
}

void ImageViewerWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;
    last_mouse_pos_ = event->pos();

    if (split_enabled_) {
        const QRectF dst = targetRect();
        const qreal split_x = dst.left() + dst.width() * split_ratio_;
        if (std::abs(event->position().x() - split_x) <= 12.0) {
            dragging_split_ = true;
            setCursor(Qt::SplitHCursor);
            return;
        }
    }
    dragging_pan_ = true;
    setCursor(Qt::ClosedHandCursor);
}

void ImageViewerWidget::mouseMoveEvent(QMouseEvent* event) {
    const QRectF dst = targetRect();
    if (dragging_split_ && dst.width() > 1.0) {
        split_ratio_ = std::clamp((event->position().x() - dst.left()) / dst.width(), 0.0, 1.0);
        update();
    } else if (dragging_pan_) {
        const QPoint delta = event->pos() - last_mouse_pos_;
        pan_ += QPointF(delta.x(), delta.y());
        last_mouse_pos_ = event->pos();
        update();
    } else if (split_enabled_ && dst.width() > 1.0) {
        const qreal split_x = dst.left() + dst.width() * split_ratio_;
        if (std::abs(event->position().x() - split_x) <= 12.0) {
            setCursor(Qt::SplitHCursor);
        } else {
            setCursor(Qt::ArrowCursor);
        }
    }

    const QImage& ref = after_img_.isNull() ? before_img_ : after_img_;
    if (!ref.isNull() && dst.contains(event->position())) {
        const int col = static_cast<int>(
            ((event->position().x() - dst.left()) / dst.width()) * ref.width());
        const int row = static_cast<int>(
            ((event->position().y() - dst.top()) / dst.height()) * ref.height());
        if (col >= 0 && col < ref.width() && row >= 0 && row < ref.height()) {
            emit pixelHovered(col, row, true);
            return;
        }
    }
    emit pixelHovered(-1, -1, false);
}

void ImageViewerWidget::mouseReleaseEvent(QMouseEvent*) {
    dragging_pan_ = false;
    dragging_split_ = false;
    setCursor(Qt::ArrowCursor);
}

void ImageViewerWidget::leaveEvent(QEvent*) {
    emit pixelHovered(-1, -1, false);
}

} // namespace rmtsensing::gui
