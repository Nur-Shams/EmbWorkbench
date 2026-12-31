#pragma once

#include "app/ThemeManager.h"
#include "core/AppSettings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QSpinBox>

namespace emb {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(ThemeManager *themeMgr,
                            AppSettings *appSettings,
                            QWidget *parent = nullptr);

private slots:
    void onApply();

private:
    ThemeManager *themeMgr_;
    AppSettings *settings_;

    QComboBox *themeCombo_ = nullptr;
    QCheckBox *aaCheck_ = nullptr;
    QCheckBox *glCheck_ = nullptr;
    QComboBox *fpsCombo_ = nullptr;
    QSpinBox *gridSizeSpin_ = nullptr;
    QCheckBox *showGridCheck_ = nullptr;
    QCheckBox *snapGridCheck_ = nullptr;
};

} // namespace emb
