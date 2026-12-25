#include "MainWindow.hpp"
#include "HistogramWidget.hpp"
#include "ImageViewerWidget.hpp"
#include "rmtsensing/filters.hpp"
#include "rmtsensing/io.hpp"
#include "rmtsensing/spectral_indices.hpp"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QStatusBar>
#include <QTextEdit>
#include <QToolBar>
#include <QVBoxLayout>
#include <algorithm>
#include <cstring>

namespace rmtsensing::gui {

namespace {

QImage to_qimage(const SatelliteImage& img) {
    if (img.empty()) return {};
    const auto stats = img.compute_band_stats(0);
    const float hi = (stats.max <= 1.5 && stats.max > 0.0) ? 1.0f : 255.0f;
    const auto rgb = img.to_rgb8(0.0f, hi);
    QImage qimg(static_cast<int>(img.width()), static_cast<int>(img.height()),
                QImage::Format_RGB888);
    for (std::size_t r = 0; r < img.height(); ++r) {
        std::memcpy(qimg.scanLine(static_cast<int>(r)), rgb.data() + r * img.width() * 3,
                    img.width() * 3);
    }
    return qimg;
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(tr("Remote-Sensing Studio 2.0 (Qt 6)"));
    resize(1280, 780);
    setupUi();
    setupMenus();
}

void MainWindow::setupUi() {
    viewer_ = new ImageViewerWidget(this);
    connect(viewer_, &ImageViewerWidget::pixelHovered, this, &MainWindow::onPixelHovered);
    setCentralWidget(viewer_);

    auto* control_widget = new QWidget(this);
    auto* layout = new QVBoxLayout(control_widget);

    // Groupe 1 : Filtres & Pipeline
    auto* filter_group = new QGroupBox(tr("Filtres & Pipeline"), control_widget);
    auto* form = new QFormLayout(filter_group);

    filter_combo_ = new QComboBox(filter_group);
    filter_combo_->addItem(tr("Expansion lineaire (legacy)"), "linear_expansion");
    filter_combo_->addItem(tr("Expansion lineaire saturee (legacy)"), "saturating_linear:2,98");
    filter_combo_->addItem(tr("Expansion logarithmique (legacy)"), "logarithmic_expansion");
    filter_combo_->addItem(tr("Expansion exponentielle (legacy)"), "exponential_expansion");
    filter_combo_->addItem(tr("Correction gamma"), "gamma");
    filter_combo_->addItem(tr("Egalisation d'histogramme"), "hist_eq");
    filter_combo_->addItem(tr("CLAHE"), "clahe");
    filter_combo_->addItem(tr("Contraste adaptatif (ACE)"), "adaptive_contrast");
    filter_combo_->addItem(tr("Nettete (Unsharp Mask)"), "sharpen");
    filter_combo_->addItem(tr("Reduction du bruit (Bilateral)"), "denoise:bilateral");
    filter_combo_->addItem(tr("Normalisation spectrale (Min-Max)"), "spectral_norm:minmax,0,255");

    param_spin_ = new QDoubleSpinBox(filter_group);
    param_spin_->setRange(0.1, 10.0);
    param_spin_->setSingleStep(0.1);
    param_spin_->setValue(1.4);

    calibration_combo_ = new QComboBox(filter_group);
    calibration_combo_->addItem(tr("Aucune"), "none");
    calibration_combo_->addItem(tr("Radiance"), "radiance");
    calibration_combo_->addItem(tr("Reflectance TOA"), "toa_reflectance");

    atmospheric_combo_ = new QComboBox(filter_group);
    atmospheric_combo_->addItem(tr("Aucune"), "none");
    atmospheric_combo_->addItem(tr("DOS1 (Dark Object Subtraction)"), "dos1");

    form->addRow(tr("Filtre :"), filter_combo_);
    form->addRow(tr("Parametre :"), param_spin_);
    form->addRow(tr("Calibration :"), calibration_combo_);
    form->addRow(tr("Atmospherique :"), atmospheric_combo_);

    auto* filter_layout = new QVBoxLayout();
    auto* apply_btn = new QPushButton(tr("Appliquer le filtre"), filter_group);
    auto* pipeline_btn = new QPushButton(tr("Executer pipeline complet"), filter_group);
    connect(apply_btn, &QPushButton::clicked, this, &MainWindow::applySelectedFilter);
    connect(pipeline_btn, &QPushButton::clicked, this, &MainWindow::runFullPipeline);

    auto* undo_row = new QHBoxLayout();
    auto* undo_btn = new QPushButton(tr("Annuler"), filter_group);
    auto* redo_btn = new QPushButton(tr("Retablir"), filter_group);
    auto* reset_btn = new QPushButton(tr("Original"), filter_group);
    connect(undo_btn, &QPushButton::clicked, this, &MainWindow::undoStep);
    connect(redo_btn, &QPushButton::clicked, this, &MainWindow::redoStep);
    connect(reset_btn, &QPushButton::clicked, this, &MainWindow::restoreOriginal);
    undo_row->addWidget(undo_btn);
    undo_row->addWidget(redo_btn);
    undo_row->addWidget(reset_btn);

    filter_layout->addWidget(apply_btn);
    filter_layout->addWidget(pipeline_btn);
    filter_layout->addLayout(undo_row);
    form->addRow(filter_layout);
    layout->addWidget(filter_group);

    // Groupe 2 : Indices spectraux (NDVI / NDWI / NBR)
    auto* idx_group = new QGroupBox(tr("Indices spectraux"), control_widget);
    auto* idx_layout = new QHBoxLayout(idx_group);
    index_combo_ = new QComboBox(idx_group);
    index_combo_->addItem(tr("NDVI (Vegetation)"), "ndvi");
    index_combo_->addItem(tr("NDWI (Eau)"), "ndwi");
    index_combo_->addItem(tr("NBR (Incendies / Brulures)"), "nbr");
    auto* idx_btn = new QPushButton(tr("Calculer"), idx_group);
    connect(idx_btn, &QPushButton::clicked, this, &MainWindow::applySpectralIndex);
    idx_layout->addWidget(index_combo_);
    idx_layout->addWidget(idx_btn);
    layout->addWidget(idx_group);

    // Options d'affichage
    auto* opts_row = new QHBoxLayout();
    split_check_ = new QCheckBox(tr("Comparer Avant / Apres"), control_widget);
    connect(split_check_, &QCheckBox::toggled, this, &MainWindow::toggleSplitView);
    cumulative_check_ = new QCheckBox(tr("Histogramme cumule"), control_widget);
    connect(cumulative_check_, &QCheckBox::toggled, this, &MainWindow::updateHistogramDisplay);
    opts_row->addWidget(split_check_);
    opts_row->addWidget(cumulative_check_);
    layout->addLayout(opts_row);

    histogram_widget_ = new HistogramWidget(control_widget);
    layout->addWidget(histogram_widget_);

    metadata_text_ = new QTextEdit(control_widget);
    metadata_text_->setReadOnly(true);
    metadata_text_->setMaximumHeight(140);
    layout->addWidget(metadata_text_);

    auto* dock = new QDockWidget(tr("Traitements & Histogramme"), this);
    dock->setWidget(control_widget);
    addDockWidget(Qt::RightDockWidgetArea, dock);

    status_label_ = new QLabel(tr("Pret"), this);
    coord_label_ = new QLabel(tr("Px: - , -"), this);
    coord_label_->setMinimumWidth(340);
    coord_label_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusBar()->addWidget(status_label_, 1);
    statusBar()->addPermanentWidget(coord_label_);
}

void MainWindow::setupMenus() {
    auto* file_menu = menuBar()->addMenu(tr("&Fichier"));
    file_menu->addAction(tr("&Ouvrir..."), QKeySequence::Open, this, &MainWindow::openImage);
    file_menu->addAction(tr("&Enregistrer sous..."), QKeySequence::Save, this,
                         &MainWindow::saveImage);
    file_menu->addSeparator();
    file_menu->addAction(tr("&Quitter"), QKeySequence::Quit, this, &QWidget::close);

    auto* edit_menu = menuBar()->addMenu(tr("&Edition"));
    edit_menu->addAction(tr("Annuler"), QKeySequence::Undo, this, &MainWindow::undoStep);
    edit_menu->addAction(tr("Retablir"), QKeySequence::Redo, this, &MainWindow::redoStep);
    edit_menu->addAction(tr("Restaurer l'original"), this, &MainWindow::restoreOriginal);

    auto* view_menu = menuBar()->addMenu(tr("&Affichage"));
    view_menu->addAction(tr("Reinitialiser le zoom"), QKeySequence("Ctrl+0"), this,
                         &MainWindow::resetZoom);
    auto* aspect_action = view_menu->addAction(tr("Conserver le ratio d'aspect"));
    aspect_action->setCheckable(true);
    aspect_action->setChecked(true);
    connect(aspect_action, &QAction::toggled, this, &MainWindow::toggleKeepAspect);

    auto* tools_menu = menuBar()->addMenu(tr("&Outils"));
    tools_menu->addAction(tr("Separer les composantes RGB"), this, &MainWindow::showRgbSplit);
    tools_menu->addAction(tr("Informations image / CRS"), this, &MainWindow::showImageInfo);

    auto* toolbar = addToolBar(tr("Principal"));
    toolbar->addAction(tr("Ouvrir"), this, &MainWindow::openImage);
    toolbar->addAction(tr("Enregistrer"), this, &MainWindow::saveImage);
    toolbar->addAction(tr("Annuler"), this, &MainWindow::undoStep);
    toolbar->addAction(tr("Retablir"), this, &MainWindow::redoStep);
    toolbar->addAction(tr("Original"), this, &MainWindow::restoreOriginal);
    toolbar->addAction(tr("Zoom 1:1"), this, &MainWindow::resetZoom);
    toolbar->addAction(tr("RGB"), this, &MainWindow::showRgbSplit);
    toolbar->addAction(tr("Infos"), this, &MainWindow::showImageInfo);
}

void MainWindow::pushState(const SatelliteImage& next) {
    if (!current_image_.empty()) {
        undo_stack_.push_back(current_image_);
        if (undo_stack_.size() > 20) {
            undo_stack_.erase(undo_stack_.begin());
        }
    }
    redo_stack_.clear();
    current_image_ = next;
    renderImage();
    updateMetadataPanel();
}

void MainWindow::openImage() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Ouvrir une image satellite"), {},
        tr("Images satellite (*.tif *.tiff *.bmp *.ppm *.pgm);;Tous les fichiers (*.*)"));
    if (path.isEmpty()) return;

    try {
        original_image_ = load_image(path.toStdString());
        current_image_ = original_image_;
        undo_stack_.clear();
        redo_stack_.clear();
        current_path_ = path;
        viewer_->resetView();
        renderImage();
        updateMetadataPanel();
        status_label_->setText(tr("Charge : %1").arg(path));
    } catch (const std::exception& ex) {
        QMessageBox::critical(this, tr("Erreur de chargement"), QString::fromUtf8(ex.what()));
    }
}

void MainWindow::saveImage() {
    if (current_image_.empty()) return;
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Enregistrer l'image"), {},
        tr("GeoTIFF (*.tif);;Bitmap 24-bit (*.bmp);;PPM (*.ppm);;PGM (*.pgm)"));
    if (path.isEmpty()) return;

    try {
        save_image(current_image_, path.toStdString());
        status_label_->setText(tr("Enregistre : %1").arg(path));
    } catch (const std::exception& ex) {
        QMessageBox::critical(this, tr("Erreur d'enregistrement"), QString::fromUtf8(ex.what()));
    }
}

void MainWindow::restoreOriginal() {
    if (original_image_.empty()) return;
    pushState(original_image_);
    status_label_->setText(tr("Image originale restauree"));
}

void MainWindow::undoStep() {
    if (undo_stack_.empty()) return;
    redo_stack_.push_back(current_image_);
    current_image_ = undo_stack_.back();
    undo_stack_.pop_back();
    renderImage();
    updateMetadataPanel();
    status_label_->setText(
        tr("Annulation effectuee (%1 etat(s) restant(s))").arg(undo_stack_.size()));
}

void MainWindow::redoStep() {
    if (redo_stack_.empty()) return;
    undo_stack_.push_back(current_image_);
    current_image_ = redo_stack_.back();
    redo_stack_.pop_back();
    renderImage();
    updateMetadataPanel();
    status_label_->setText(tr("Retablissement effectue"));
}

void MainWindow::applySelectedFilter() {
    if (current_image_.empty()) return;
    try {
        QString spec = filter_combo_->currentData().toString();
        const double p = param_spin_->value();
        if (spec == "gamma")
            spec = QString("gamma:%1").arg(p);
        else if (spec == "sharpen")
            spec = QString("sharpen:%1,1.0").arg(p);
        else if (spec == "clahe")
            spec = QString("clahe:8,8,%1").arg(p);
        else if (spec == "adaptive_contrast")
            spec = QString("adaptive_contrast:3,%1,3.0").arg(p);

        auto filter = create_filter_by_name(spec.toStdString());
        pushState(filter->apply(current_image_));
        status_label_->setText(tr("Filtre applique : %1").arg(spec));
    } catch (const std::exception& ex) {
        QMessageBox::warning(this, tr("Erreur filtre"), QString::fromUtf8(ex.what()));
    }
}

void MainWindow::runFullPipeline() {
    if (original_image_.empty()) return;
    try {
        ProcessingPipeline pipe;
        CalibrationConfig cal;
        const QString cal_mode = calibration_combo_->currentData().toString();
        if (cal_mode == "radiance")
            cal.mode = CalibrationConfig::Mode::Radiance;
        else if (cal_mode == "toa_reflectance")
            cal.mode = CalibrationConfig::Mode::ToaReflectance;
        pipe.set_calibration(cal);

        AtmosphericCorrectionConfig atm;
        if (atmospheric_combo_->currentData().toString() == "dos1") {
            atm.mode = AtmosphericCorrectionConfig::Mode::DarkObjectSubtraction;
        }
        pipe.set_atmospheric_correction(atm);

        const QString spec = filter_combo_->currentData().toString();
        pipe.add_filter_spec(spec.toStdString());

        PipelineReport report;
        pushState(pipe.run(original_image_, &report));
        status_label_->setText(tr("Pipeline execute en %1 ms (checksum %2)")
                                   .arg(report.elapsed_ms, 0, 'f', 2)
                                   .arg(QString::fromStdString(report.output_checksum_fnv64)));
    } catch (const std::exception& ex) {
        QMessageBox::critical(this, tr("Erreur pipeline"), QString::fromUtf8(ex.what()));
    }
}

void MainWindow::applySpectralIndex() {
    if (original_image_.empty() || original_image_.band_count() < 2) {
        QMessageBox::information(this, tr("Indice spectral"),
                                 tr("Ouvrez une image multi-bandes (au moins 2 bandes)."));
        return;
    }
    try {
        const QString id = index_combo_->currentData().toString();
        SatelliteImage idx;
        SpectralIndexType type = SpectralIndexType::NDVI;
        if (id == "ndvi") {
            const int r = find_band_by_type(original_image_, BandType::Red);
            const int n = find_band_by_type(original_image_, BandType::NIR);
            const std::size_t rb = (r >= 0) ? static_cast<std::size_t>(r) : 0;
            const std::size_t nb = (n >= 0)
                                       ? static_cast<std::size_t>(n)
                                       : std::min<std::size_t>(1, original_image_.band_count() - 1);
            idx = compute_ndvi(original_image_, rb, nb);
            type = SpectralIndexType::NDVI;
        } else if (id == "ndwi") {
            const int g = find_band_by_type(original_image_, BandType::Green);
            const int n = find_band_by_type(original_image_, BandType::NIR);
            const std::size_t gb = (g >= 0)
                                       ? static_cast<std::size_t>(g)
                                       : std::min<std::size_t>(1, original_image_.band_count() - 1);
            const std::size_t nb = (n >= 0)
                                       ? static_cast<std::size_t>(n)
                                       : std::min<std::size_t>(2, original_image_.band_count() - 1);
            idx = compute_ndwi(original_image_, gb, nb);
            type = SpectralIndexType::NDWI;
        } else {
            const int n = find_band_by_type(original_image_, BandType::NIR);
            const int s = find_band_by_type(original_image_, BandType::SWIR2);
            const std::size_t nb = (n >= 0)
                                       ? static_cast<std::size_t>(n)
                                       : std::min<std::size_t>(1, original_image_.band_count() - 1);
            const std::size_t sb = (s >= 0) ? static_cast<std::size_t>(s) : 0;
            idx = compute_nbr(original_image_, nb, sb);
            type = SpectralIndexType::NBR;
        }
        pushState(colorize_index(idx, type));
        const auto s = idx.compute_band_stats(0);
        status_label_->setText(tr("Indice %1 calcule (min=%2, max=%3, mean=%4)")
                                   .arg(id.toUpper())
                                   .arg(s.min, 0, 'f', 2)
                                   .arg(s.max, 0, 'f', 2)
                                   .arg(s.mean, 0, 'f', 2));
    } catch (const std::exception& ex) {
        QMessageBox::warning(this, tr("Erreur indice"), QString::fromUtf8(ex.what()));
    }
}

void MainWindow::showImageInfo() {
    if (current_image_.empty()) return;
    const auto& m = current_image_.metadata();
    const auto bb = m.bounds(current_image_.width(), current_image_.height());
    QMessageBox::information(
        this, tr("Informations satellite"),
        tr("Dimensions : %1 x %2 (%3 bandes)\nCapteur : %4\nUnites : %5\nCRS : %6\n"
           "Emprise : [%7, %8] -> [%9, %10]")
            .arg(current_image_.width())
            .arg(current_image_.height())
            .arg(current_image_.band_count())
            .arg(QString::fromStdString(m.sensor.empty() ? "inconnu" : m.sensor))
            .arg(QString::fromStdString(m.units))
            .arg(m.projection.is_valid() ? QString("%1:%2")
                                               .arg(QString::fromStdString(m.projection.authority))
                                               .arg(m.projection.epsg_code)
                                         : tr("non defini"))
            .arg(bb.min_x)
            .arg(bb.min_y)
            .arg(bb.max_x)
            .arg(bb.max_y));
}

void MainWindow::showRgbSplit() {
    if (current_image_.band_count() < 3) return;
    const std::array<QString, 3> names = {tr("Rouge"), tr("Vert"), tr("Bleu")};
    for (std::size_t b = 0; b < 3; ++b) {
        auto* win = new QLabel();
        win->setWindowTitle(tr("Composante %1").arg(names[b]));
        win->setPixmap(QPixmap::fromImage(to_qimage(current_image_.extract_band(b))));
        win->setAttribute(Qt::WA_DeleteOnClose);
        win->show();
    }
}

void MainWindow::toggleKeepAspect(bool checked) { viewer_->setKeepAspect(checked); }

void MainWindow::toggleSplitView(bool checked) { viewer_->setSplitEnabled(checked); }

void MainWindow::resetZoom() { viewer_->resetView(); }

void MainWindow::updateHistogramDisplay() {
    histogram_widget_->setShowCumulative(cumulative_check_->isChecked());
}

void MainWindow::onPixelHovered(int col, int row, bool inside) {
    if (!inside || current_image_.empty() || col < 0 || row < 0 ||
        static_cast<std::size_t>(col) >= current_image_.width() ||
        static_cast<std::size_t>(row) >= current_image_.height()) {
        coord_label_->setText(tr("Px: - , -"));
        return;
    }

    const auto geo = current_image_.metadata().transform.pixel_to_geo(col, row);
    QString values;
    const std::size_t nb = std::min<std::size_t>(3, current_image_.band_count());
    for (std::size_t b = 0; b < nb; ++b) {
        if (b > 0) values += ",";
        values += QString::number(
            current_image_.at(b, static_cast<std::size_t>(row), static_cast<std::size_t>(col)), 'f',
            1);
    }

    coord_label_->setText(tr("Px(%1,%2) | Geo(%3, %4) | [%5]")
                              .arg(col)
                              .arg(row)
                              .arg(geo.first, 0, 'f', 1)
                              .arg(geo.second, 0, 'f', 1)
                              .arg(values));
}

void MainWindow::renderImage() {
    viewer_->setImages(to_qimage(original_image_), to_qimage(current_image_));
    histogram_widget_->setImage(current_image_);
}

void MainWindow::updateMetadataPanel() {
    const auto& m = current_image_.metadata();
    QString txt = tr("Capteur : %1\nDimensions : %2x%3 (%4 bandes)\nUnites : %5\n")
                      .arg(QString::fromStdString(m.sensor.empty() ? "N/A" : m.sensor))
                      .arg(current_image_.width())
                      .arg(current_image_.height())
                      .arg(current_image_.band_count())
                      .arg(QString::fromStdString(m.units));
    if (m.projection.is_valid()) {
        txt += tr("CRS : EPSG:%1 (%2)\n")
                   .arg(m.projection.epsg_code)
                   .arg(QString::fromStdString(m.projection.crs_name));
    }
    for (std::size_t b = 0; b < current_image_.band_count(); ++b) {
        const auto s = current_image_.compute_band_stats(b);
        txt += tr("B%1: min=%2 max=%3 mean=%4\n")
                   .arg(b)
                   .arg(s.min, 0, 'f', 1)
                   .arg(s.max, 0, 'f', 1)
                   .arg(s.mean, 0, 'f', 1);
    }
    metadata_text_->setPlainText(txt);
}

} // namespace rmtsensing::gui
