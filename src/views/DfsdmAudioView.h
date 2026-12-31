#pragma once

#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "dsp/AudioDsp.h"
#include "dsp/FftEngine.h"
#include "transports/TransportManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QWidget>
#include <deque>
#include <vector>

class QCustomPlot;
class QCPColorMap;

namespace emb {

/**
 * Custom crisp 360-degree Polar Radar widget for Directional Audio Source Mapping (DoA).
 */
class PolarDoaWidget : public QWidget {
    Q_OBJECT

public:
    explicit PolarDoaWidget(QWidget *parent = nullptr);

    void setDoaData(const dsp::DoaResult &doa,
                    const std::vector<dsp::MicPosition> &mics,
                    double steerAngleDeg);
    void setDarkTheme(bool isDark);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    dsp::DoaResult doa_;
    std::vector<dsp::MicPosition> mics_;
    double steerAngleDeg_ = 0.0;
    bool isDark_ = true;
};

class DfsdmAudioModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit DfsdmAudioModule(DataBus *dataBus, TransportManager *transportMgr, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("dfsdm_audio"); }
    QString title() const override { return QStringLiteral("DFSDM Audio & DoA"); }
    QString tooltip() const override { return QStringLiteral("DFSDM Spectrum Analyzer, Directional Audio Mapping & Noise Cancellation"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

public slots:
    void applyTheme(bool isDark);
    void refreshSessions();

private slots:
    void updateDfsdmCalculation();
    void onApplyDfsdmToMcu();
    void onApplyNoiseToMcu();
    void onAudioTick();
    void onExportWav();

private:
    void stylePlot(QCustomPlot *plot, bool isDark);

    DataBus *dataBus_;
    TransportManager *transportMgr_;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    // DFSDM / MEMS Hardware Controls
    QComboBox *sessionCombo_ = nullptr;
    QSpinBox *pdmClockSpin_ = nullptr;
    QComboBox *sincOrderCombo_ = nullptr;
    QSpinBox *fosrSpin_ = nullptr;
    QSpinBox *iosrSpin_ = nullptr;
    QSpinBox *rightShiftSpin_ = nullptr;
    QDoubleSpinBox *gainDbSpin_ = nullptr;
    QCheckBox *hpfCheck_ = nullptr;
    QLabel *dfsdmCalcLabel_ = nullptr;

    // Mic Array & Simulator Controls
    QComboBox *arrayPresetCombo_ = nullptr;
    QDoubleSpinBox *arrayRadiusSpin_ = nullptr;
    QSlider *simAngleSlider_ = nullptr;
    QLabel *simAngleValLabel_ = nullptr;
    QSlider *simNoiseSlider_ = nullptr;
    QCheckBox *simEnableCheck_ = nullptr;

    // Noise Cancellation Controls
    QComboBox *ncTargetCombo_ = nullptr;
    QComboBox *ncAlgoCombo_ = nullptr;
    QDoubleSpinBox *ncStrengthSpin_ = nullptr;
    QComboBox *fftWindowCombo_ = nullptr;

    // Main Visualizers
    QCustomPlot *spectrumPlot_ = nullptr;
    QCustomPlot *spectrogramPlot_ = nullptr;
    QCPColorMap *colorMap_ = nullptr;
    PolarDoaWidget *polarWidget_ = nullptr;
    QLabel *metricsHudLabel_ = nullptr;

    QTimer *audioTimer_ = nullptr;
    double simTimeSec_ = 0.0;
    std::deque<std::vector<double>> waterfallHistory_;
    std::vector<std::vector<double>> lastRecordedChannels_;
    bool isDark_ = true;
    std::uint8_t txSeq_ = 0;
};

} // namespace emb
