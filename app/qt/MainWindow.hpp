#pragma once

#include "rmtsensing/pipeline.hpp"
#include "rmtsensing/satellite_data.hpp"

#include <QMainWindow>
#include <QString>
#include <vector>

class QLabel;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QTextEdit;

namespace rmtsensing::gui {

class HistogramWidget;
class ImageViewerWidget;

/// Fenetre principale Qt 6 remplacant l'architecture MDI MFC (RmtSensingFrame/View/Doc).
class MainWindow final : public QMainWindow {
    Q_OBJECT
  public:
    explicit MainWindow(QWidget* parent = nullptr);

  private slots:
    void openImage();
    void saveImage();
    void restoreOriginal();
    void undoStep();
    void redoStep();
    void applySelectedFilter();
    void runFullPipeline();
    void applySpectralIndex();
    void showImageInfo();
    void showRgbSplit();
    void toggleKeepAspect(bool checked);
    void toggleSplitView(bool checked);
    void resetZoom();
    void updateHistogramDisplay();
    void onPixelHovered(int col, int row, bool inside);

  private:
    void setupUi();
    void setupMenus();
    void pushState(const SatelliteImage& next);
    void renderImage();
    void updateMetadataPanel();

    SatelliteImage original_image_;
    SatelliteImage current_image_;
    std::vector<SatelliteImage> undo_stack_;
    std::vector<SatelliteImage> redo_stack_;
    QString current_path_;

    ImageViewerWidget* viewer_ = nullptr;
    QLabel* status_label_ = nullptr;
    QLabel* coord_label_ = nullptr;
    QTextEdit* metadata_text_ = nullptr;
    HistogramWidget* histogram_widget_ = nullptr;
    QComboBox* filter_combo_ = nullptr;
    QDoubleSpinBox* param_spin_ = nullptr;
    QComboBox* calibration_combo_ = nullptr;
    QComboBox* atmospheric_combo_ = nullptr;
    QComboBox* index_combo_ = nullptr;
    QCheckBox* split_check_ = nullptr;
    QCheckBox* cumulative_check_ = nullptr;
};

} // namespace rmtsensing::gui
