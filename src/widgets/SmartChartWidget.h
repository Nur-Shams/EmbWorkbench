#pragma once

#include "core/DataBus.h"

#include <QChart>
#include <QChartView>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHash>
#include <QLabel>
#include <QLineSeries>
#include <QMenu>
#include <QPushButton>
#include <QScatterSeries>
#include <QSet>
#include <QToolButton>
#include <QValueAxis>
#include <QWidget>

namespace emb {

enum class DynamicProcMode {
    Raw = 0,
    MovingAverage,
    EmaLowpass,
    DcRemove,
    Derivative,
    EnvelopeAbs,
    QuickFft
};

/**
 * Interactive QChart pane with built-in HUD:
 *  - Per-chart channel/source selection & custom line colors
 *  - Legend toggle, zoom/reset, anti-aliasing & OpenGL settings
 *  - Horizontal threshold line & live breach detection badge
 *  - Automatic peak detection markers + live Max/Min/Vpp/RMS/Mean stats bar
 *  - Dynamic per-chart signal processing (MovAvg, EMA, DC Remove, dy/dt, Envelope, Quick FFT)
 */
class SmartChartWidget : public QWidget {
    Q_OBJECT

public:
    explicit SmartChartWidget(int chartIndex, DataBus *dataBus, QWidget *parent = nullptr);

    void applyTheme(bool isDark);
    void applyRenderSettings(bool antialiasing, bool openGl);

    void setAutoAcceptChannels(bool accept) { autoAcceptChannels_ = accept; }
    void bindChannel(const QString &uri, bool enabled = true);
    void clearAssignedChannels();
    void refreshChannelMenu();

    void updateData(double windowSeconds,
                    bool autoScaleY,
                    bool triggeredMode,
                    double triggerTime,
                    bool triggerFound);
    bool savePng(const QString &filePath);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onResetZoom();
    void onOpenColorPicker();

private:
    static QColor defaultColorFor(int idx);
    void rebuildSeriesStyle(const QString &uri);
    std::vector<SamplePoint> applyDynamicProcessing(const std::vector<SamplePoint> &pts) const;

    int chartIndex_ = 0;
    DataBus *dataBus_;
    bool isDark_ = true;
    bool useOpenGl_ = false;
    bool autoAcceptChannels_ = false;
    bool userZoomed_ = false;

    // HUD controls
    QToolButton *sourcesBtn_ = nullptr;
    QMenu *sourcesMenu_ = nullptr;
    QComboBox *procCombo_ = nullptr;
    QToolButton *legendBtn_ = nullptr;
    QToolButton *threshBtn_ = nullptr;
    QDoubleSpinBox *threshSpin_ = nullptr;
    QToolButton *peakBtn_ = nullptr;
    QLabel *breachBadge_ = nullptr;
    QLabel *statsHudLabel_ = nullptr;

    // Qt Charts
    QChart *chart_ = nullptr;
    QChartView *chartView_ = nullptr;
    QValueAxis *axisX_ = nullptr;
    QValueAxis *axisY_ = nullptr;

    QHash<QString, QLineSeries *> seriesMap_;
    QHash<QString, QColor> colorMap_;
    QSet<QString> selectedChannels_;
    QLineSeries *thresholdSeries_ = nullptr;
    QScatterSeries *peakSeries_ = nullptr;
    int colorCounter_ = 0;
};

} // namespace emb
