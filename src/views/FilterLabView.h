#pragma once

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

class QCustomPlot;

namespace emb {

class FilterLabModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit FilterLabModule(DataBus *dataBus, TransportManager *transportMgr, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("filter_lab"); }
    QString title() const override { return QStringLiteral("FIR & IIR Filter Lab"); }
    QString tooltip() const override { return QStringLiteral("FIR/IIR Designer, Responses, Quantization & Remote Hardware Filter Compare"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

public slots:
    void applyTheme(bool isDark);
    void refreshSessionsAndChannels();

private slots:
    void recomputeFilter();
    void onPushToMcu();
    void onToggleRemoteBypass(bool bypassed);
    void onCompareTick();

private:
    void stylePlot(QCustomPlot *plot, bool isDark);

    DataBus *dataBus_;
    TransportManager *transportMgr_;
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

    // Tab 1: Filter Response Plots
    QCustomPlot *magPlot_ = nullptr;
    QCustomPlot *phasePlot_ = nullptr;
    QCustomPlot *impulsePlot_ = nullptr;
    QCustomPlot *pzPlot_ = nullptr;

    // Tab 2: Raw vs Hardware Filtered Compare
    QComboBox *rawChanCombo_ = nullptr;
    QComboBox *hwFiltChanCombo_ = nullptr;
    QCheckBox *overlayIdealCheck_ = nullptr;
    QLabel *compareStatsLabel_ = nullptr;
    QCustomPlot *comparePlot_ = nullptr;
    QCustomPlot *residualPlot_ = nullptr;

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
