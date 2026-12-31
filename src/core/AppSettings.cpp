#include "core/AppSettings.h"

#include <QSettings>

namespace emb {

AppSettings::AppSettings(QObject *parent) : QObject(parent) {
    QSettings s;
    chartAntialiasing_ = s.value(QStringLiteral("charts/antialiasing"), true).toBool();
    chartOpenGl_ = s.value(QStringLiteral("charts/opengl"), false).toBool();
    chartTargetFps_ = qBound(15, s.value(QStringLiteral("charts/fps"), 60).toInt(), 120);
    dashboardGridSize_ = qBound(4, s.value(QStringLiteral("dashboard/gridSize"), 10).toInt(), 40);
    dashboardShowGrid_ = s.value(QStringLiteral("dashboard/showGrid"), true).toBool();
    dashboardSnapToGrid_ = s.value(QStringLiteral("dashboard/snapToGrid"), true).toBool();
}

void AppSettings::setChartAntialiasing(bool enabled) {
    if (chartAntialiasing_ == enabled) return;
    chartAntialiasing_ = enabled;
    QSettings().setValue(QStringLiteral("charts/antialiasing"), enabled);
    emit settingsChanged();
}

void AppSettings::setChartOpenGl(bool enabled) {
    if (chartOpenGl_ == enabled) return;
    chartOpenGl_ = enabled;
    QSettings().setValue(QStringLiteral("charts/opengl"), enabled);
    emit settingsChanged();
}

void AppSettings::setChartTargetFps(int fps) {
    const int clamped = qBound(15, fps, 120);
    if (chartTargetFps_ == clamped) return;
    chartTargetFps_ = clamped;
    QSettings().setValue(QStringLiteral("charts/fps"), clamped);
    emit settingsChanged();
}

void AppSettings::setDashboardGridSize(int px) {
    const int clamped = qBound(4, px, 40);
    if (dashboardGridSize_ == clamped) return;
    dashboardGridSize_ = clamped;
    QSettings().setValue(QStringLiteral("dashboard/gridSize"), clamped);
    emit settingsChanged();
}

void AppSettings::setDashboardShowGrid(bool show) {
    if (dashboardShowGrid_ == show) return;
    dashboardShowGrid_ = show;
    QSettings().setValue(QStringLiteral("dashboard/showGrid"), show);
    emit settingsChanged();
}

void AppSettings::setDashboardSnapToGrid(bool snap) {
    if (dashboardSnapToGrid_ == snap) return;
    dashboardSnapToGrid_ = snap;
    QSettings().setValue(QStringLiteral("dashboard/snapToGrid"), snap);
    emit settingsChanged();
}

} // namespace emb
