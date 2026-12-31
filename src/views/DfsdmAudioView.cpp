#include "views/DfsdmAudioView.h"

#include "core/EmbeddedControlProtocol.h"
#include "qcustomplot.h"

#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QSplitter>
#include <QVBoxLayout>
#include <cmath>
#include <numbers>

namespace emb {

// ============================================================================
// PolarDoaWidget — 360-degree Directional Audio Source Radar
// ============================================================================
PolarDoaWidget::PolarDoaWidget(QWidget *parent) : QWidget(parent) {
    setMinimumSize(300, 300);
}

void PolarDoaWidget::setDoaData(const dsp::DoaResult &doa,
                               const std::vector<dsp::MicPosition> &mics,
                               double steerAngleDeg) {
    doa_ = doa;
    mics_ = mics;
    steerAngleDeg_ = steerAngleDeg;
    update();
}

void PolarDoaWidget::setDarkTheme(bool isDark) {
    isDark_ = isDark;
    update();
}

void PolarDoaWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor bg = isDark_ ? QColor(0x1e, 0x1e, 0x1e) : QColor(0xff, 0xff, 0xff);
    const QColor gridCol = isDark_ ? QColor(0x3a, 0x3a, 0x3a) : QColor(0xd8, 0xd8, 0xd8);
    const QColor textCol = isDark_ ? QColor(0xd4, 0xd4, 0xd4) : QColor(0x33, 0x33, 0x33);
    p.fillRect(rect(), bg);

    const double side = std::min(width(), height()) - 76.0;
    if (side < 60.0) return;
    const double R = side * 0.5;
    const QPointF center(width() * 0.5, height() * 0.5 + 4.0);

    // Title
    p.setPen(textCol);
    QFont f = font();
    f.setBold(true);
    p.setFont(f);
    p.drawText(QRectF(0, 6, width(), 20), Qt::AlignCenter,
               QStringLiteral("Directional Audio Source Map (SRP-PHAT 360°)"));

    // Concentric range circles & radial spokes
    p.setPen(QPen(gridCol, 1.0));
    for (int ring = 1; ring <= 4; ++ring) {
        const double r = R * (ring / 4.0);
        p.drawEllipse(center, r, r);
    }
    f.setBold(false);
    f.setPointSize(9);
    p.setFont(f);
    for (int deg = 0; deg < 360; deg += 45) {
        const double rad = deg * std::numbers::pi / 180.0;
        const QPointF edge(center.x() + R * std::cos(rad), center.y() - R * std::sin(rad));
        p.setPen(QPen(gridCol, 1.0, Qt::DotLine));
        p.drawLine(center, edge);

        const QPointF lblPos(center.x() + (R + 15.0) * std::cos(rad),
                             center.y() - (R + 15.0) * std::sin(rad));
        p.setPen(textCol);
        p.drawText(QRectF(lblPos.x() - 18, lblPos.y() - 8, 36, 16), Qt::AlignCenter,
                   QStringLiteral("%1°").arg(deg));
    }

    // SRP-PHAT spatial energy polygon
    if (!doa_.anglesDeg.empty() && doa_.anglesDeg.size() == doa_.spatialPower.size()) {
        QPainterPath lobe;
        for (std::size_t i = 0; i < doa_.anglesDeg.size(); ++i) {
            const double rad = doa_.anglesDeg[i] * std::numbers::pi / 180.0;
            const double r = R * (0.15 + 0.85 * doa_.spatialPower[i]);
            const QPointF pt(center.x() + r * std::cos(rad), center.y() - r * std::sin(rad));
            if (i == 0) lobe.moveTo(pt);
            else lobe.lineTo(pt);
        }
        lobe.closeSubpath();
        p.setBrush(QColor(79, 193, 255, 65));
        p.setPen(QPen(QColor(0x4f, 0xc1, 0xff), 2.0));
        p.drawPath(lobe);

        // Peak azimuth vector
        const double peakRad = doa_.estimatedAzimuthDeg * std::numbers::pi / 180.0;
        const QPointF peakPt(center.x() + R * 0.96 * std::cos(peakRad),
                             center.y() - R * 0.96 * std::sin(peakRad));
        p.setPen(QPen(QColor(0x4e, 0xc9, 0xb0), 3.0));
        p.drawLine(center, peakPt);
        p.setBrush(QColor(0x4e, 0xc9, 0xb0));
        p.drawEllipse(peakPt, 5.5, 5.5);
    }

    // Draw MEMS microphone array dots at center (scaled)
    double maxMicR = 1.0;
    for (const auto &m : mics_) maxMicR = std::max(maxMicR, std::hypot(m.xMm, m.yMm));
    p.setBrush(QColor(0xdc, 0xdc, 0xaa));
    p.setPen(QPen(QColor(0x1e, 0x1e, 0x1e), 1.0));
    for (const auto &m : mics_) {
        const double sx = (m.xMm / maxMicR) * (R * 0.22);
        const double sy = (m.yMm / maxMicR) * (R * 0.22);
        p.drawEllipse(QPointF(center.x() + sx, center.y() - sy), 4.0, 4.0);
    }

    // HUD readout at bottom
    p.setPen(QColor(0x4e, 0xc9, 0xb0));
    f.setBold(true);
    f.setPointSize(10);
    p.setFont(f);
    p.drawText(QRectF(8, height() - 24, width() - 16, 20), Qt::AlignCenter,
               QStringLiteral("Est. Source: %1°   |   Confidence: %2%   |   Mics: %3")
                   .arg(doa_.estimatedAzimuthDeg, 0, 'f', 1)
                   .arg(doa_.confidence * 100.0, 0, 'f', 0)
                   .arg(mics_.size()));
}

// ============================================================================
// DfsdmAudioModule
// ============================================================================
DfsdmAudioModule::DfsdmAudioModule(DataBus *dataBus, TransportManager *transportMgr, QWidget *parent)
    : QObject(parent), dataBus_(dataBus), transportMgr_(transportMgr) {
    // ---- Side Bar: DFSDM Hardware Controls + Mic Array + Noise Cancellation ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(8);

    // 1. MEMS / DFSDM Hardware Control
    auto *dfsdmGrp = new QGroupBox(QStringLiteral("MEMS / DFSDM Hardware Control"), sbInner);
    auto *dForm = new QFormLayout(dfsdmGrp);
    dForm->setSpacing(5);

    sessionCombo_ = new QComboBox(dfsdmGrp);
    pdmClockSpin_ = new QSpinBox(dfsdmGrp);
    pdmClockSpin_->setRange(256, 6144);
    pdmClockSpin_->setSuffix(QStringLiteral(" kHz"));
    pdmClockSpin_->setValue(2048);

    sincOrderCombo_ = new QComboBox(dfsdmGrp);
    sincOrderCombo_->addItems({QStringLiteral("FastSinc"), QStringLiteral("Sinc1"), QStringLiteral("Sinc2"),
                               QStringLiteral("Sinc3"), QStringLiteral("Sinc4"), QStringLiteral("Sinc5")});
    sincOrderCombo_->setCurrentIndex(3); // Sinc3

    fosrSpin_ = new QSpinBox(dfsdmGrp);
    fosrSpin_->setRange(1, 1024);
    fosrSpin_->setValue(128);

    iosrSpin_ = new QSpinBox(dfsdmGrp);
    iosrSpin_->setRange(1, 256);
    iosrSpin_->setValue(1);

    rightShiftSpin_ = new QSpinBox(dfsdmGrp);
    rightShiftSpin_->setRange(0, 31);
    rightShiftSpin_->setValue(4);

    gainDbSpin_ = new QDoubleSpinBox(dfsdmGrp);
    gainDbSpin_->setRange(-24.0, 36.0);
    gainDbSpin_->setSuffix(QStringLiteral(" dB"));
    gainDbSpin_->setValue(6.0);

    hpfCheck_ = new QCheckBox(QStringLiteral("Hardware DC-Blocker / HPF"), dfsdmGrp);
    hpfCheck_->setChecked(true);

    dfsdmCalcLabel_ = new QLabel(dfsdmGrp);
    dfsdmCalcLabel_->setWordWrap(true);
    dfsdmCalcLabel_->setStyleSheet(QStringLiteral("font-size: 11px; color: #4ec9b0;"));

    auto *applyDfsdmBtn = new QPushButton(QStringLiteral("Apply DFSDM Config to MCU"), dfsdmGrp);

    dForm->addRow(QStringLiteral("MCU Link:"), sessionCombo_);
    dForm->addRow(QStringLiteral("PDM Clock:"), pdmClockSpin_);
    dForm->addRow(QStringLiteral("Sinc Order:"), sincOrderCombo_);
    dForm->addRow(QStringLiteral("FOSR:"), fosrSpin_);
    dForm->addRow(QStringLiteral("IOSR:"), iosrSpin_);
    dForm->addRow(QStringLiteral("Right Shift:"), rightShiftSpin_);
    dForm->addRow(QStringLiteral("Digital Gain:"), gainDbSpin_);
    dForm->addRow(hpfCheck_);
    dForm->addRow(dfsdmCalcLabel_);
    dForm->addRow(applyDfsdmBtn);
    sbLayout->addWidget(dfsdmGrp);

    // 2. Mic Array & Acoustic Simulator
    auto *arrGrp = new QGroupBox(QStringLiteral("MEMS Array && DoA Source"), sbInner);
    auto *aForm = new QFormLayout(arrGrp);
    aForm->setSpacing(5);

    arrayPresetCombo_ = new QComboBox(arrGrp);
    arrayPresetCombo_->addItems({QStringLiteral("4-Mic Circular Array"),
                                 QStringLiteral("6-Mic Circular Array"),
                                 QStringLiteral("8-Mic Circular Array"),
                                 QStringLiteral("4-Mic Square Array"),
                                 QStringLiteral("2-Mic Linear Array")});

    arrayRadiusSpin_ = new QDoubleSpinBox(arrGrp);
    arrayRadiusSpin_->setRange(10.0, 200.0);
    arrayRadiusSpin_->setSuffix(QStringLiteral(" mm"));
    arrayRadiusSpin_->setValue(45.0);

    simEnableCheck_ = new QCheckBox(QStringLiteral("Live Acoustic Array Simulator"), arrGrp);
    simEnableCheck_->setChecked(true);

    simAngleSlider_ = new QSlider(Qt::Horizontal, arrGrp);
    simAngleSlider_->setRange(0, 358);
    simAngleSlider_->setValue(130);
    simAngleValLabel_ = new QLabel(QStringLiteral("130°"), arrGrp);

    simNoiseSlider_ = new QSlider(Qt::Horizontal, arrGrp);
    simNoiseSlider_->setRange(0, 100);
    simNoiseSlider_->setValue(25);

    auto *angRow = new QHBoxLayout();
    angRow->addWidget(simAngleSlider_, 1);
    angRow->addWidget(simAngleValLabel_);

    aForm->addRow(QStringLiteral("Geometry:"), arrayPresetCombo_);
    aForm->addRow(QStringLiteral("Radius:"), arrayRadiusSpin_);
    aForm->addRow(simEnableCheck_);
    aForm->addRow(QStringLiteral("Sim Angle:"), angRow);
    aForm->addRow(QStringLiteral("Sim Noise:"), simNoiseSlider_);
    sbLayout->addWidget(arrGrp);

    // 3. Noise Cancellation Toolkit
    auto *ncGrp = new QGroupBox(QStringLiteral("Audio Noise Cancellation"), sbInner);
    auto *ncForm = new QFormLayout(ncGrp);
    ncForm->setSpacing(5);

    ncTargetCombo_ = new QComboBox(ncGrp);
    ncTargetCombo_->addItems({QStringLiteral("Host Software DSP (Real-Time)"),
                              QStringLiteral("Remote Embedded Hardware")});

    ncAlgoCombo_ = new QComboBox(ncGrp);
    ncAlgoCombo_->addItems({QStringLiteral("Spectral Subtraction"),
                            QStringLiteral("Wiener Filter"),
                            QStringLiteral("RLS Adaptive (Eigen)"),
                            QStringLiteral("NLMS Adaptive (Ref Mic)"),
                            QStringLiteral("Voice Bandpass (250-3800 Hz)"),
                            QStringLiteral("Bypass (Raw)")});

    ncStrengthSpin_ = new QDoubleSpinBox(ncGrp);
    ncStrengthSpin_->setRange(0.2, 5.0);
    ncStrengthSpin_->setSingleStep(0.2);
    ncStrengthSpin_->setValue(1.8);

    fftWindowCombo_ = new QComboBox(ncGrp);
    fftWindowCombo_->addItems({QStringLiteral("Hann"), QStringLiteral("Blackman-Harris"),
                               QStringLiteral("Hamming"), QStringLiteral("Flat-Top"),
                               QStringLiteral("Rectangular")});

    auto *applyNcBtn = new QPushButton(QStringLiteral("Push NC Config to MCU"), ncGrp);
    applyNcBtn->setProperty("secondary", true);
    auto *exportWavBtn = new QPushButton(QStringLiteral("Export Multi-Ch WAV"), ncGrp);
    exportWavBtn->setProperty("secondary", true);

    ncForm->addRow(QStringLiteral("Execution:"), ncTargetCombo_);
    ncForm->addRow(QStringLiteral("Algorithm:"), ncAlgoCombo_);
    ncForm->addRow(QStringLiteral("Strength:"), ncStrengthSpin_);
    ncForm->addRow(QStringLiteral("FFT Window:"), fftWindowCombo_);
    ncForm->addRow(applyNcBtn);
    ncForm->addRow(exportWavBtn);
    sbLayout->addWidget(ncGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main Workspace: Spectrum + Waterfall Spectrogram | Polar DoA Radar ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(10, 10, 10, 10);
    mainLayout->setSpacing(6);

    metricsHudLabel_ = new QLabel(QStringLiteral("DFSDM Audio Analyzer Ready"), mainView_);
    metricsHudLabel_->setStyleSheet(QStringLiteral("font-weight: 600; color: #4ec9b0;"));
    mainLayout->addWidget(metricsHudLabel_);

    auto *hSplit = new QSplitter(Qt::Horizontal, mainView_);

    // Left: FFT Magnitude + Waterfall Spectrogram
    auto *leftSpec = new QWidget(hSplit);
    auto *leftLayout = new QVBoxLayout(leftSpec);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);

    spectrumPlot_ = new QCustomPlot(leftSpec);
    spectrumPlot_->xAxis->setLabel(QStringLiteral("Frequency (Hz)"));
    spectrumPlot_->yAxis->setLabel(QStringLiteral("Magnitude (dBFS)"));
    spectrumPlot_->legend->setVisible(true);

    spectrogramPlot_ = new QCustomPlot(leftSpec);
    spectrogramPlot_->xAxis->setLabel(QStringLiteral("Frequency (Hz)"));
    spectrogramPlot_->yAxis->setLabel(QStringLiteral("History Frames"));
    colorMap_ = new QCPColorMap(spectrogramPlot_->xAxis, spectrogramPlot_->yAxis);
    colorMap_->setGradient(QCPColorGradient::gpThermal);
    colorMap_->setInterpolate(true);

    leftLayout->addWidget(spectrumPlot_, 1);
    leftLayout->addWidget(spectrogramPlot_, 1);

    // Right: Polar DoA Source Map
    polarWidget_ = new PolarDoaWidget(hSplit);

    hSplit->addWidget(leftSpec);
    hSplit->addWidget(polarWidget_);
    hSplit->setSizes({680, 380});
    mainLayout->addWidget(hSplit, 1);

    // Wire controls
    connect(pdmClockSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(sincOrderCombo_, &QComboBox::currentIndexChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(fosrSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(iosrSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(rightShiftSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(simAngleSlider_, &QSlider::valueChanged, this, [this](int val) {
        simAngleValLabel_->setText(QStringLiteral("%1°").arg(val));
    });

    connect(applyDfsdmBtn, &QPushButton::clicked, this, &DfsdmAudioModule::onApplyDfsdmToMcu);
    connect(applyNcBtn, &QPushButton::clicked, this, &DfsdmAudioModule::onApplyNoiseToMcu);
    connect(exportWavBtn, &QPushButton::clicked, this, &DfsdmAudioModule::onExportWav);
    connect(transportMgr_, &TransportManager::sessionsChanged, this, &DfsdmAudioModule::refreshSessions);

    applyTheme(true);
    refreshSessions();
    updateDfsdmCalculation();

    audioTimer_ = new QTimer(this);
    audioTimer_->setInterval(80);
    connect(audioTimer_, &QTimer::timeout, this, &DfsdmAudioModule::onAudioTick);
    audioTimer_->start();
}

QString DfsdmAudioModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M12 3a3 3 0 0 1 3 3v5a3 3 0 0 1-6 0V6a3 3 0 0 1 3-3z'/>"
        "<path d='M19 10v1a7 7 0 0 1-14 0v-1M12 18v3M8 21h8'/>"
        "</svg>");
}

void DfsdmAudioModule::stylePlot(QCustomPlot *plot, bool isDark) {
    const QColor bg = isDark ? QColor(QStringLiteral("#1e1e1e")) : QColor(QStringLiteral("#ffffff"));
    const QColor fg = isDark ? QColor(QStringLiteral("#d4d4d4")) : QColor(QStringLiteral("#333333"));
    const QColor grid = isDark ? QColor(QStringLiteral("#333333")) : QColor(QStringLiteral("#e5e5e5"));
    plot->setBackground(QBrush(bg));
    plot->axisRect()->setBackground(QBrush(bg));
    for (QCPAxis *ax : {plot->xAxis, plot->yAxis}) {
        ax->setBasePen(QPen(fg, 1));
        ax->setTickPen(QPen(fg, 1));
        ax->setTickLabelColor(fg);
        ax->setLabelColor(fg);
        ax->grid()->setPen(QPen(grid, 1));
    }
    plot->legend->setBrush(QBrush(isDark ? QColor(37, 37, 38, 210) : QColor(255, 255, 255, 210)));
    plot->legend->setBorderPen(QPen(grid));
    plot->legend->setTextColor(fg);
    plot->replot(QCustomPlot::rpQueuedReplot);
}

void DfsdmAudioModule::applyTheme(bool isDark) {
    isDark_ = isDark;
    stylePlot(spectrumPlot_, isDark);
    stylePlot(spectrogramPlot_, isDark);
    polarWidget_->setDarkTheme(isDark);
}

void DfsdmAudioModule::refreshSessions() {
    sessionCombo_->clear();
    for (const auto &s : transportMgr_->sessions()) {
        sessionCombo_->addItem(s.displayName, s.id);
    }
}

void DfsdmAudioModule::updateDfsdmCalculation() {
    const auto info = dsp::DfsdmCalculator::analyze(
        pdmClockSpin_->value(), sincOrderCombo_->currentIndex(),
        fosrSpin_->value(), iosrSpin_->value(), rightShiftSpin_->value());
    dfsdmCalcLabel_->setText(QString::fromStdString(info.summary));
    dfsdmCalcLabel_->setStyleSheet(info.overflowRisk
                                       ? QStringLiteral("font-size: 11px; color: #f44747; font-weight: 600;")
                                       : QStringLiteral("font-size: 11px; color: #4ec9b0;"));
}

void DfsdmAudioModule::onApplyDfsdmToMcu() {
    const QString sid = sessionCombo_->currentData().toString();
    if (sid.isEmpty()) return;
    DfsdmHardwareConfig cfg;
    cfg.pdmClockKhz = pdmClockSpin_->value();
    cfg.sincOrder = sincOrderCombo_->currentIndex();
    cfg.fosr = fosrSpin_->value();
    cfg.iosr = iosrSpin_->value();
    cfg.rightBitShift = rightShiftSpin_->value();
    cfg.digitalGainDb = gainDbSpin_->value();
    cfg.hpfEnabled = hpfCheck_->isChecked();
    cfg.beamSteerDeg = simAngleSlider_->value();
    transportMgr_->sendToTransport(sid, EmbeddedControlProtocol::makeDfsdmConfigJson(cfg));
}

void DfsdmAudioModule::onApplyNoiseToMcu() {
    const QString sid = sessionCombo_->currentData().toString();
    if (sid.isEmpty()) return;
    NoiseCancelConfig cfg;
    cfg.runOnHardware = (ncTargetCombo_->currentIndex() == 1);
    static const char *algos[] = {"spectral_sub", "wiener", "rls", "nlms", "bandpass", "bypass"};
    cfg.algorithm = QString::fromLatin1(algos[qBound(0, ncAlgoCombo_->currentIndex(), 5)]);
    cfg.suppressionDb = ncStrengthSpin_->value() * 10.0;
    transportMgr_->sendToTransport(sid, EmbeddedControlProtocol::makeNoiseCancelJson(cfg));
}

void DfsdmAudioModule::onAudioTick() {
    if (!simEnableCheck_->isChecked() || !mainView_->isVisible()) return;

    const auto dfsdmInfo = dsp::DfsdmCalculator::analyze(
        pdmClockSpin_->value(), sincOrderCombo_->currentIndex(),
        fosrSpin_->value(), iosrSpin_->value(), rightShiftSpin_->value());
    const double fs = std::clamp(dfsdmInfo.outputSampleRateHz, 8000.0, 48000.0);

    static const dsp::ArrayPreset presets[] = {
        dsp::ArrayPreset::Circular4, dsp::ArrayPreset::Circular6, dsp::ArrayPreset::Circular8,
        dsp::ArrayPreset::Square4, dsp::ArrayPreset::Linear2
    };
    const auto mics = dsp::DoaEstimator::presetGeometry(
        presets[qBound(0, arrayPresetCombo_->currentIndex(), 4)], arrayRadiusSpin_->value());

    const double noiseStd = simNoiseSlider_->value() * 0.008;
    const double targetAngle = static_cast<double>(simAngleSlider_->value());
    constexpr std::size_t frameN = 512;

    auto channels = dsp::DoaEstimator::simulateMicArrayFrame(mics, fs, frameN, targetAngle, noiseStd, simTimeSec_);
    simTimeSec_ += static_cast<double>(frameN) / fs;
    lastRecordedChannels_ = channels;

    // Run DoA localization (SRP-PHAT)
    const auto doa = dsp::DoaEstimator::estimateSrpPhat(channels, mics, fs);
    polarWidget_->setDoaData(doa, mics, targetAngle);

    // Publish live DoA azimuth onto DataBus so Charts/Dashboard/NodeFlow can subscribe!
    const double ts = dataBus_->elapsedSeconds();
    dataBus_->publishSample(QStringLiteral("dfsdm://doa/azimuth_deg"), ts, doa.estimatedAzimuthDeg);

    if (!spectrumPlot_->isVisible()) return;

    // Noise cancellation
    static const dsp::NoiseAlgo algoMap[] = {
        dsp::NoiseAlgo::SpectralSubtraction, dsp::NoiseAlgo::WienerFilter,
        dsp::NoiseAlgo::RlsAdaptive, dsp::NoiseAlgo::NlmsAdaptive,
        dsp::NoiseAlgo::VoiceBandpass, dsp::NoiseAlgo::Bypass
    };
    const auto algo = algoMap[qBound(0, ncAlgoCombo_->currentIndex(), 5)];
    const auto ncOut = dsp::NoiseCanceller::process(
        channels[0], channels.size() > 1 ? channels[1] : channels[0],
        fs, algo, 32, 0.08, ncStrengthSpin_->value());

    // FFT Spectrum (Raw vs Denoised)
    static const dsp::FftWindow winMap[] = {
        dsp::FftWindow::Hann, dsp::FftWindow::BlackmanHarris, dsp::FftWindow::Hamming,
        dsp::FftWindow::FlatTop, dsp::FftWindow::Rectangular
    };
    const auto winType = winMap[qBound(0, fftWindowCombo_->currentIndex(), 4)];
    const auto rawSpec = dsp::FftEngine::computeSpectrum(channels[0], fs, winType);
    const auto cleanSpec = dsp::FftEngine::computeSpectrum(ncOut.cleaned, fs, winType);

    QVector<double> fx(rawSpec.freqHz.begin(), rawSpec.freqHz.end());
    QVector<double> rawDb(rawSpec.magDb.begin(), rawSpec.magDb.end());
    QVector<double> cleanDb(cleanSpec.magDb.begin(), cleanSpec.magDb.end());

    spectrumPlot_->clearGraphs();
    auto *gRaw = spectrumPlot_->addGraph();
    gRaw->setName(QStringLiteral("Raw Mic0 (dBFS)"));
    gRaw->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.4));
    gRaw->setData(fx, rawDb, true);

    auto *gClean = spectrumPlot_->addGraph();
    gClean->setName(QStringLiteral("Denoised (%1)").arg(ncAlgoCombo_->currentText().split(' ').first()));
    gClean->setPen(QPen(QColor(QStringLiteral("#4ec9b0")), 2.0));
    gClean->setData(fx, cleanDb, true);

    spectrumPlot_->xAxis->setRange(0.0, 0.5 * fs);
    spectrumPlot_->yAxis->setRange(-100.0, 5.0);
    spectrumPlot_->replot(QCustomPlot::rpQueuedReplot);

    // Waterfall Spectrogram
    constexpr std::size_t maxRows = 40;
    waterfallHistory_.push_back(cleanSpec.magDb);
    while (waterfallHistory_.size() > maxRows) waterfallHistory_.pop_front();

    const int nx = static_cast<int>(cleanSpec.magDb.size());
    const int ny = static_cast<int>(waterfallHistory_.size());
    if (nx > 1 && ny > 0) {
        colorMap_->data()->setSize(nx, ny);
        colorMap_->data()->setRange(QCPRange(0.0, 0.5 * fs), QCPRange(0.0, static_cast<double>(ny)));
        for (int y = 0; y < ny; ++y) {
            const auto &row = waterfallHistory_[static_cast<std::size_t>(y)];
            const int lim = std::min(nx, static_cast<int>(row.size()));
            for (int x = 0; x < lim; ++x) {
                colorMap_->data()->setCell(x, y, row[static_cast<std::size_t>(x)]);
            }
        }
        colorMap_->setDataRange(QCPRange(-95.0, -5.0));
        spectrogramPlot_->xAxis->setRange(0.0, 0.5 * fs);
        spectrogramPlot_->yAxis->setRange(0.0, static_cast<double>(maxRows));
        spectrogramPlot_->replot(QCustomPlot::rpQueuedReplot);
    }

    metricsHudLabel_->setText(
        QStringLiteral("Fs: %1 Hz   |   Peak: %2 Hz (%3 dBFS)   |   DoA: %4° (Target: %5°)   |   SNR Gain: %6 dB")
            .arg(fs, 0, 'f', 0)
            .arg(cleanSpec.peakFreqHz, 0, 'f', 0)
            .arg(cleanSpec.peakMagDb, 0, 'f', 1)
            .arg(doa.estimatedAzimuthDeg, 0, 'f', 1)
            .arg(targetAngle, 0, 'f', 0)
            .arg(ncOut.snrImprovementDb, 0, 'f', 1));
}

void DfsdmAudioModule::onExportWav() {
    if (lastRecordedChannels_.empty()) return;
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Export Multi-Channel DFSDM Audio"),
        QStringLiteral("dfsdm_capture.wav"), QStringLiteral("WAV Audio (*.wav)"));
    if (path.isEmpty()) return;
    const auto info = dsp::DfsdmCalculator::analyze(
        pdmClockSpin_->value(), sincOrderCombo_->currentIndex(),
        fosrSpin_->value(), iosrSpin_->value(), rightShiftSpin_->value());
    dsp::writeWav16(path.toStdString(), lastRecordedChannels_,
                    static_cast<int>(std::clamp(info.outputSampleRateHz, 8000.0, 48000.0)));
}

} // namespace emb
