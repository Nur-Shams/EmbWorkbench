#pragma once

#include "core/AppSettings.h"
#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "dsp/AudioDsp.h"
#include "dsp/FftEngine.h"
#include "transports/TransportManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QImage>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QWidget>
#include <deque>
#include <vector>

#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>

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
    void setAntialiasing(bool enabled);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    dsp::DoaResult doa_;
    std::vector<dsp::MicPosition> mics_;
    double steerAngleDeg_ = 0.0;
    bool isDark_ = true;
    bool antialiasing_ = true;
};

/**
 * Real-time 2D Spatial Audio Intensity Heat Map displayed under the Directional Audio Source Map.
 * Projects directional SRP-PHAT spatial energy & MEMS array geometry onto a 2D Cartesian acoustic field.
 */
class AcousticHeatmapWidget : public QWidget {
    Q_OBJECT

public:
    explicit AcousticHeatmapWidget(QWidget *parent = nullptr);

    void updateField(const dsp::DoaResult &doa,
                     const std::vector<dsp::MicPosition> &mics,
                     double peakDb);
    void setDarkTheme(bool isDark);
    void setAntialiasing(bool enabled);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void rebuildHeatmapImage();

    dsp::DoaResult doa_;
    std::vector<dsp::MicPosition> mics_;
    double peakDb_ = -40.0;
    QImage fieldImg_;
    bool isDark_ = true;
    bool antialiasing_ = true;
};

/**
 * High-speed QImage-backed scrolling Waterfall Spectrogram widget (replaces QCPColorMap).
 */
class WaterfallWidget : public QWidget {
    Q_OBJECT

public:
    explicit WaterfallWidget(QWidget *parent = nullptr);

    void pushSpectrumRow(const std::vector<double> &magDb, double nyquistHz);
    void setDarkTheme(bool isDark);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    std::deque<std::vector<double>> history_;
    double nyquistHz_ = 8000.0;
    QImage img_;
    bool isDark_ = true;
    static constexpr std::size_t kMaxRows = 64;
};

class DfsdmAudioModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit DfsdmAudioModule(DataBus *dataBus,
                              TransportManager *transportMgr,
                              AppSettings *settings = nullptr,
                              QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("dfsdm_audio"); }
    QString title() const override { return QStringLiteral("DFSDM Audio & DoA"); }
    QString tooltip() const override { return QStringLiteral("DFSDM Spectrum Analyzer, Directional Audio Mapping, Intensity Heatmap & Noise Cancellation"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

public slots:
    void applyTheme(bool isDark);
    void applySettings();
    void refreshSessions();

private slots:
    void updateDfsdmCalculation();
    void onApplyDfsdmToMcu();
    void onApplyNoiseToMcu();
    void onAudioTick();
    void onExportWav();

private:
    DataBus *dataBus_;
    TransportManager *transportMgr_;
    AppSettings *settings_ = nullptr;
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

    // Main Visualizers (Qt6::Charts + Waterfall + Polar DoA + Acoustic Intensity Heatmap)
    QChart *spectrumChart_ = nullptr;
    QChartView *spectrumView_ = nullptr;
    QValueAxis *specAxisX_ = nullptr;
    QValueAxis *specAxisY_ = nullptr;
    QLineSeries *rawSpecSeries_ = nullptr;
    QLineSeries *cleanSpecSeries_ = nullptr;

    WaterfallWidget *waterfallWidget_ = nullptr;
    PolarDoaWidget *polarWidget_ = nullptr;
    AcousticHeatmapWidget *heatmapWidget_ = nullptr;
    QLabel *metricsHudLabel_ = nullptr;

    QTimer *audioTimer_ = nullptr;
    double simTimeSec_ = 0.0;
    std::vector<std::vector<double>> lastRecordedChannels_;
    bool isDark_ = true;
    std::uint8_t txSeq_ = 0;
};

} // namespace emb
