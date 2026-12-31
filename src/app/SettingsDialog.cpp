#include "app/SettingsDialog.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace emb {

SettingsDialog::SettingsDialog(ThemeManager *themeMgr,
                               AppSettings *appSettings,
                               QWidget *parent)
    : QDialog(parent), themeMgr_(themeMgr), settings_(appSettings) {
    setWindowTitle(QStringLiteral("EmbWorkbench Settings"));
    setMinimumWidth(420);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 14, 14, 12);
    root->setSpacing(10);

    // 1. Appearance & Theme
    auto *uiGrp = new QGroupBox(QStringLiteral("Appearance"), this);
    auto *uiForm = new QFormLayout(uiGrp);
    uiForm->setSpacing(6);

    themeCombo_ = new QComboBox(uiGrp);
    themeCombo_->addItem(QStringLiteral("Qt Creator Flat Dark"), true);
    themeCombo_->addItem(QStringLiteral("Qt Creator Flat Light"), false);
    themeCombo_->setCurrentIndex(themeMgr_->isDark() ? 0 : 1);
    uiForm->addRow(QStringLiteral("Color Theme:"), themeCombo_);
    root->addWidget(uiGrp);

    // 2. QChart Rendering & Performance
    auto *chartGrp = new QGroupBox(QStringLiteral("QChart Rendering && Performance"), this);
    auto *cForm = new QFormLayout(chartGrp);
    cForm->setSpacing(6);

    aaCheck_ = new QCheckBox(QStringLiteral("Enable Chart Anti-Aliasing (smoother curves)"), chartGrp);
    aaCheck_->setChecked(settings_->chartAntialiasing());

    glCheck_ = new QCheckBox(QStringLiteral("Enable OpenGL Acceleration (GPU fast rendering)"), chartGrp);
    glCheck_->setChecked(settings_->chartOpenGl());

    fpsCombo_ = new QComboBox(chartGrp);
    fpsCombo_->addItem(QStringLiteral("60 FPS (Smooth)"), 60);
    fpsCombo_->addItem(QStringLiteral("30 FPS (Balanced)"), 30);
    fpsCombo_->addItem(QStringLiteral("20 FPS (Low CPU)"), 20);
    const int fpsIdx = fpsCombo_->findData(settings_->chartTargetFps());
    fpsCombo_->setCurrentIndex(fpsIdx >= 0 ? fpsIdx : 0);

    cForm->addRow(aaCheck_);
    cForm->addRow(glCheck_);
    cForm->addRow(QStringLiteral("Target Frame Rate:"), fpsCombo_);
    root->addWidget(chartGrp);

    // 3. Dashboard Designer Defaults
    auto *dashGrp = new QGroupBox(QStringLiteral("Dashboard UI Designer Grid"), this);
    auto *dForm = new QFormLayout(dashGrp);
    dForm->setSpacing(6);

    gridSizeSpin_ = new QSpinBox(dashGrp);
    gridSizeSpin_->setRange(4, 40);
    gridSizeSpin_->setSuffix(QStringLiteral(" px"));
    gridSizeSpin_->setValue(settings_->dashboardGridSize());

    showGridCheck_ = new QCheckBox(QStringLiteral("Show Designer Grid in Edit Mode"), dashGrp);
    showGridCheck_->setChecked(settings_->dashboardShowGrid());

    snapGridCheck_ = new QCheckBox(QStringLiteral("Snap Widgets to Grid"), dashGrp);
    snapGridCheck_->setChecked(settings_->dashboardSnapToGrid());

    dForm->addRow(QStringLiteral("Grid Spacing:"), gridSizeSpin_);
    dForm->addRow(showGridCheck_);
    dForm->addRow(snapGridCheck_);
    root->addWidget(dashGrp);

    // Buttons
    auto *btnRow = new QHBoxLayout();
    auto *applyBtn = new QPushButton(QStringLiteral("Apply"), this);
    applyBtn->setProperty("secondary", true);
    auto *okBtn = new QPushButton(QStringLiteral("OK"), this);
    auto *cancelBtn = new QPushButton(QStringLiteral("Cancel"), this);
    cancelBtn->setProperty("secondary", true);
    btnRow->addStretch();
    btnRow->addWidget(applyBtn);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    root->addLayout(btnRow);

    connect(applyBtn, &QPushButton::clicked, this, &SettingsDialog::onApply);
    connect(okBtn, &QPushButton::clicked, this, [this]() {
        onApply();
        accept();
    });
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
}

void SettingsDialog::onApply() {
    themeMgr_->setDark(themeCombo_->currentData().toBool());
    settings_->setChartAntialiasing(aaCheck_->isChecked());
    settings_->setChartOpenGl(glCheck_->isChecked());
    settings_->setChartTargetFps(fpsCombo_->currentData().toInt());
    settings_->setDashboardGridSize(gridSizeSpin_->value());
    settings_->setDashboardShowGrid(showGridCheck_->isChecked());
    settings_->setDashboardSnapToGrid(snapGridCheck_->isChecked());
}

} // namespace emb
