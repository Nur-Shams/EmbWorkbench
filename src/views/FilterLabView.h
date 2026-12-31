#pragma once

#include "core/AppSettings.h"
#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "dsp/FilterDesign.h"
#include "transports/TransportManager.h"
#include "widgets/CodeEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QWidget>

#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QScatterSeries>
#include <QtCharts/QValueAxis>

namespace emb {

class FilterLabModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit FilterLabModule(DataBus *dataBus,
                             TransportManager *transportMgr,
                             AppSettings *settings = nullptr,
                             QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("filter_lab"); }
    QString title() const override { return QStringLiteral("FIR & IIR Filter Lab"); }
    QString tooltip() const override { return QStringLiteral("FIR/IIR Designer, Responses, Quantization & Remote Hardware Filter Compare"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

public slots:
    void applyTheme(bool isDark);
    void applySettings();
    void refreshSessionsAndChannels();

private slots:
    void recomputeFilter();
    void onPushToMcu();
    void onToggleRemoteBypass(bool bypassed);
    void onCompareTick();

private:
    struct ChartPane {
        QChart *chart = nullptr;
        QChartView *view = nullptr;
        QValueAxis *axisX = nullptr;
        QValueAxis *axisY = nullptr;
        QValueAxis *axisY2 = nullptr;
    };

    ChartPane createChartPane(QWidget *parent,
                              const QString &xLabel,
                              const QString &yLabel,
                              const QString &y2Label = {});
    void styleChartPane(ChartPane &pane, bool isDark);

    DataBus *dataBus_;
    TransportManager *transportMgr_;
    AppSettings *settings_ = nullptr;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    // Design controls (Side Bar)
    QComboBox *classCombo_ = nullptr;
    QComboBox *bandCombo_ = nullptr;
    QComboBox *methodCombo_ = nullptr;
    QDoubleSpinBox *fsSpin_ = nullptr;
    QDoubleSpinBox *fc1Spin_ = nullptr;
    QDoubleSpinBox *fc2Spin_ = nullptr;
    QSpinBox *orderSpin_ = nullptr;
    QDoubleSpinBox *paramSpin_ = nullptr; // Kaiser beta / Chebyshev ripple / Q
    QComboBox *quantCombo_ = nullptr;
    QLabel *stabilityLabel_ = nullptr;

    // Remote Hardware Sync
    QComboBox *targetSessionCombo_ = nullptr;
    QComboBox *protoFormatCombo_ = nullptr;
    QPushButton *bypassBtn_ = nullptr;

    // Tab 1: Filter Response Charts (Qt Charts)
    ChartPane magPane_;
    QLineSeries *magIdealSeries_ = nullptr;
    QLineSeries *magQuantSeries_ = nullptr;

    ChartPane phasePane_;
    QLineSeries *phaseSeries_ = nullptr;
    QLineSeries *gdSeries_ = nullptr;

    ChartPane impulsePane_;
    QLineSeries *impulseSeries_ = nullptr;
    QLineSeries *stepSeries_ = nullptr;

    ChartPane pzPane_;
    QLineSeries *unitCircleSeries_ = nullptr;
    QScatterSeries *polesSeries_ = nullptr;
    QScatterSeries *zerosSeries_ = nullptr;

    // Tab 2: Raw vs Hardware Filtered Compare
    QComboBox *rawChanCombo_ = nullptr;
    QComboBox *hwFiltChanCombo_ = nullptr;
    QCheckBox *overlayIdealCheck_ = nullptr;
    QLabel *compareStatsLabel_ = nullptr;

    ChartPane comparePane_;
    QLineSeries *cmpRawSeries_ = nullptr;
    QLineSeries *cmpHwSeries_ = nullptr;
    QLineSeries *cmpIdealSeries_ = nullptr;

    ChartPane residualPane_;
    QLineSeries *residualSeries_ = nullptr;

    // Tab 3: Code & Protocol Export
    CodeEditor *codeEditor_ = nullptr;
    CodeEditor *protoPreview_ = nullptr;

    dsp::FilterDesignResult idealFilter_;
    dsp::FilterDesignResult quantFilter_;
    QTimer *compareTimer_ = nullptr;
    bool isDark_ = true;
    std::uint8_t txSeq_ = 0;
};

} // namespace emb
