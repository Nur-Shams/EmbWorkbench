#pragma once

#include <QObject>

namespace emb {

/**
 * Centralized application preferences persisted via QSettings,
 * broadcasting live updates to charts, themes, and the dashboard designer.
 */
class AppSettings : public QObject {
    Q_OBJECT

public:
    explicit AppSettings(QObject *parent = nullptr);

    bool chartAntialiasing() const { return chartAntialiasing_; }
    void setChartAntialiasing(bool enabled);

    bool chartOpenGl() const { return chartOpenGl_; }
    void setChartOpenGl(bool enabled);

    int chartTargetFps() const { return chartTargetFps_; }
    void setChartTargetFps(int fps);

    int dashboardGridSize() const { return dashboardGridSize_; }
    void setDashboardGridSize(int px);

    bool dashboardShowGrid() const { return dashboardShowGrid_; }
    void setDashboardShowGrid(bool show);

    bool dashboardSnapToGrid() const { return dashboardSnapToGrid_; }
    void setDashboardSnapToGrid(bool snap);

signals:
    void settingsChanged();

private:
    bool chartAntialiasing_ = true;
    bool chartOpenGl_ = false;
    int chartTargetFps_ = 60;
    int dashboardGridSize_ = 10;
    bool dashboardShowGrid_ = true;
    bool dashboardSnapToGrid_ = true;
};

} // namespace emb
