#include "views/FilterLabView.h"

#include "core/EmbeddedControlProtocol.h"
#include "qcustomplot.h"

#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>
#include <cmath>
#include <numbers>

namespace emb {

FilterLabModule::FilterLabModule(DataBus *dataBus, TransportManager *transportMgr, QWidget *parent)
    : QObject(parent), dataBus_(dataBus), transportMgr_(transportMgr) {
    // ---- Side Bar: Filter Spec + Remote MCU Sync ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(8);

    auto *specGrp = new QGroupBox(QStringLiteral("Filter Specification"), sbInner);
    auto *form = new QFormLayout(specGrp);
    form->setSpacing(6);

    classCombo_ = new QComboBox(specGrp);
    classCombo_->addItems({QStringLiteral("FIR (Linear Phase)"), QStringLiteral("IIR (SOS Biquad Cascade)")});

    bandCombo_ = new QComboBox(specGrp);
    bandCombo_->addItems({QStringLiteral("Lowpass"), QStringLiteral("Highpass"),
                          QStringLiteral("Bandpass"), QStringLiteral("Bandstop"),
                          QStringLiteral("Notch"), QStringLiteral("Peaking EQ")});

    methodCombo_ = new QComboBox(specGrp);
    methodCombo_->addItems({QStringLiteral("FIR: Hamming"), QStringLiteral("FIR: Hann"),
                            QStringLiteral("FIR: Blackman"), QStringLiteral("FIR: Kaiser"),
                            QStringLiteral("FIR: Rectangular"), QStringLiteral("IIR: Butterworth"),
                            QStringLiteral("IIR: Chebyshev I"), QStringLiteral("IIR: RBJ Biquad")});
    methodCombo_->setCurrentIndex(3); // Kaiser default

    fsSpin_ = new QDoubleSpinBox(specGrp);
    fsSpin_->setRange(10.0, 1'000'000.0);
    fsSpin_->setDecimals(1);
    fsSpin_->setSuffix(QStringLiteral(" Hz"));
    fsSpin_->setValue(200.0);

    fc1Spin_ = new QDoubleSpinBox(specGrp);
    fc1Spin_->setRange(0.1, 500'000.0);
    fc1Spin_->setDecimals(2);
    fc1Spin_->setSuffix(QStringLiteral(" Hz"));
    fc1Spin_->setValue(8.0);

    fc2Spin_ = new QDoubleSpinBox(specGrp);
    fc2Spin_->setRange(0.1, 500'000.0);
    fc2Spin_->setDecimals(2);
    fc2Spin_->setSuffix(QStringLiteral(" Hz"));
    fc2Spin_->setValue(40.0);

    orderSpin_ = new QSpinBox(specGrp);
    orderSpin_->setRange(1, 255);
    orderSpin_->setValue(31);

    paramSpin_ = new QDoubleSpinBox(specGrp);
    paramSpin_->setRange(0.1, 20.0);
    paramSpin_->setDecimals(2);
    paramSpin_->setValue(5.65);

    quantCombo_ = new QComboBox(specGrp);
    quantCombo_->addItems({QStringLiteral("Float32 (ARM FPU)"),
                           QStringLiteral("Q15 (int16 Fixed-Point)"),
                           QStringLiteral("Q31 (int32 Fixed-Point)"),
                           QStringLiteral("Double (Reference)")});

    stabilityLabel_ = new QLabel(QStringLiteral("Status: STABLE"), specGrp);
    stabilityLabel_->setStyleSheet(QStringLiteral("color: #4ec9b0; font-weight: 600;"));

    form->addRow(QStringLiteral("Class:"), classCombo_);
    form->addRow(QStringLiteral("Band:"), bandCombo_);
    form->addRow(QStringLiteral("Method:"), methodCombo_);
    form->addRow(QStringLiteral("Sample Rate:"), fsSpin_);
    form->addRow(QStringLiteral("Cutoff Fc1:"), fc1Spin_);
    form->addRow(QStringLiteral("Cutoff Fc2:"), fc2Spin_);
    form->addRow(QStringLiteral("Taps / Order:"), orderSpin_);
    form->addRow(QStringLiteral("Beta / Ripple / Q:"), paramSpin_);
    form->addRow(QStringLiteral("Quantization:"), quantCombo_);
    form->addRow(stabilityLabel_);
    sbLayout->addWidget(specGrp);

    // Remote Hardware Control
    auto *mcuGrp = new QGroupBox(QStringLiteral("Remote Embedded Hardware"), sbInner);
    auto *mcuForm = new QFormLayout(mcuGrp);
    mcuForm->setSpacing(6);

    targetSessionCombo_ = new QComboBox(mcuGrp);
    protoFormatCombo_ = new QComboBox(mcuGrp);
    protoFormatCombo_->addItems({QStringLiteral("JSON-RPC Command"), QStringLiteral("Binary TLV (CRC16)")});
    auto *pushBtn = new QPushButton(QStringLiteral("Push Coefficients to MCU"), mcuGrp);
    bypassBtn_ = new QPushButton(QStringLiteral("Remote Filter: ACTIVE"), mcuGrp);
    bypassBtn_->setCheckable(true);
    bypassBtn_->setProperty("secondary", true);

    mcuForm->addRow(QStringLiteral("Link:"), targetSessionCombo_);
    mcuForm->addRow(QStringLiteral("Format:"), protoFormatCombo_);
    mcuForm->addRow(pushBtn);
    mcuForm->addRow(bypassBtn_);
    sbLayout->addWidget(mcuGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main Workspace: 3 Tabs ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    auto *tabs = new QTabWidget(mainView_);

    // Tab 1: 2x2 Filter Response Grid
    auto *respPage = new QWidget(tabs);
    auto *grid = new QGridLayout(respPage);
    grid->setSpacing(8);

    magPlot_ = new QCustomPlot(respPage);
    magPlot_->xAxis->setLabel(QStringLiteral("Frequency (Hz)"));
    magPlot_->yAxis->setLabel(QStringLiteral("Magnitude (dB)"));
    magPlot_->legend->setVisible(true);
    magPlot_->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);

    phasePlot_ = new QCustomPlot(respPage);
    phasePlot_->xAxis->setLabel(QStringLiteral("Frequency (Hz)"));
    phasePlot_->yAxis->setLabel(QStringLiteral("Phase (deg)"));
    phasePlot_->yAxis2->setVisible(true);
    phasePlot_->yAxis2->setLabel(QStringLiteral("Group Delay (samples)"));
    phasePlot_->legend->setVisible(true);
    phasePlot_->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);

    impulsePlot_ = new QCustomPlot(respPage);
    impulsePlot_->xAxis->setLabel(QStringLiteral("Sample Index (n)"));
    impulsePlot_->yAxis->setLabel(QStringLiteral("Amplitude"));
    impulsePlot_->legend->setVisible(true);

    pzPlot_ = new QCustomPlot(respPage);
    pzPlot_->xAxis->setLabel(QStringLiteral("Real(z)"));
    pzPlot_->yAxis->setLabel(QStringLiteral("Imag(z)"));
    pzPlot_->legend->setVisible(true);

    grid->addWidget(magPlot_, 0, 0);
    grid->addWidget(phasePlot_, 0, 1);
    grid->addWidget(impulsePlot_, 1, 0);
    grid->addWidget(pzPlot_, 1, 1);
    tabs->addTab(respPage, QStringLiteral("Filter Responses && Pole-Zero"));

    // Tab 2: Raw vs Hardware Filtered Data Viewer
    auto *cmpPage = new QWidget(tabs);
    auto *cmpLayout = new QVBoxLayout(cmpPage);
    auto *cmpTop = new QHBoxLayout();
    rawChanCombo_ = new QComboBox(cmpPage);
    hwFiltChanCombo_ = new QComboBox(cmpPage);
    overlayIdealCheck_ = new QCheckBox(QStringLiteral("Overlay Host Ideal Reference"), cmpPage);
    overlayIdealCheck_->setChecked(true);
    compareStatsLabel_ = new QLabel(QStringLiteral("Select Raw & HW Filtered channels (or start Demo Simulator)."), cmpPage);
    compareStatsLabel_->setStyleSheet(QStringLiteral("color: #4ec9b0; font-weight: 600;"));

    cmpTop->addWidget(new QLabel(QStringLiteral("Raw Channel:"), cmpPage));
    cmpTop->addWidget(rawChanCombo_, 1);
    cmpTop->addWidget(new QLabel(QStringLiteral("HW Filtered:"), cmpPage));
    cmpTop->addWidget(hwFiltChanCombo_, 1);
    cmpTop->addWidget(overlayIdealCheck_);
    cmpLayout->addLayout(cmpTop);
    cmpLayout->addWidget(compareStatsLabel_);

    comparePlot_ = new QCustomPlot(cmpPage);
    comparePlot_->xAxis->setLabel(QStringLiteral("Time (s)"));
    comparePlot_->yAxis->setLabel(QStringLiteral("Signal"));
    comparePlot_->legend->setVisible(true);

    residualPlot_ = new QCustomPlot(cmpPage);
    residualPlot_->xAxis->setLabel(QStringLiteral("Time (s)"));
    residualPlot_->yAxis->setLabel(QStringLiteral("Error (HW - Ideal)"));
    residualPlot_->legend->setVisible(true);

    cmpLayout->addWidget(comparePlot_, 2);
    cmpLayout->addWidget(residualPlot_, 1);
    tabs->addTab(cmpPage, QStringLiteral("Raw vs. Hardware Filtered Viewer"));

    // Tab 3: CMSIS-DSP C Header & Control Packet
    auto *codePage = new QWidget(tabs);
    auto *codeLayout = new QVBoxLayout(codePage);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(10);

    codeLayout->addWidget(new QLabel(QStringLiteral("Generated CMSIS-DSP / C Header:"), codePage));
    codeEditor_ = new CodeEditor(codePage);
    codeEditor_->setReadOnly(true);
    codeEditor_->setFont(mono);
    codeLayout->addWidget(codeEditor_, 2);

    codeLayout->addWidget(new QLabel(QStringLiteral("Remote MCU Control Packet Preview (JSON-RPC):"), codePage));
    protoPreview_ = new CodeEditor(codePage);
    protoPreview_->setReadOnly(true);
    protoPreview_->setFont(mono);
    codeLayout->addWidget(protoPreview_, 1);
    tabs->addTab(codePage, QStringLiteral("CMSIS-DSP Export && MCU Packet"));

    mainLayout->addWidget(tabs);

    // Wire reactive design updates
    auto triggerDesign = [this]() { recomputeFilter(); };
    connect(classCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (idx == 0 && methodCombo_->currentIndex() >= 5) methodCombo_->setCurrentIndex(3);
        if (idx == 1 && methodCombo_->currentIndex() < 5) {
            methodCombo_->setCurrentIndex(5);
            if (orderSpin_->value() > 8) orderSpin_->setValue(4);
        }
        recomputeFilter();
    });
    connect(bandCombo_, &QComboBox::currentIndexChanged, this, triggerDesign);
    connect(methodCombo_, &QComboBox::currentIndexChanged, this, triggerDesign);
    connect(fsSpin_, &QDoubleSpinBox::valueChanged, this, triggerDesign);
    connect(fc1Spin_, &QDoubleSpinBox::valueChanged, this, triggerDesign);
    connect(fc2Spin_, &QDoubleSpinBox::valueChanged, this, triggerDesign);
    connect(orderSpin_, &QSpinBox::valueChanged, this, triggerDesign);
    connect(paramSpin_, &QDoubleSpinBox::valueChanged, this, triggerDesign);
    connect(quantCombo_, &QComboBox::currentIndexChanged, this, triggerDesign);

    connect(pushBtn, &QPushButton::clicked, this, &FilterLabModule::onPushToMcu);
    connect(bypassBtn_, &QPushButton::toggled, this, &FilterLabModule::onToggleRemoteBypass);

    connect(transportMgr_, &TransportManager::sessionsChanged, this, &FilterLabModule::refreshSessionsAndChannels);
    connect(dataBus_, &DataBus::channelAdded, this, &FilterLabModule::refreshSessionsAndChannels);

    applyTheme(true);
    refreshSessionsAndChannels();
    recomputeFilter();

    compareTimer_ = new QTimer(this);
    compareTimer_->setInterval(120);
    connect(compareTimer_, &QTimer::timeout, this, &FilterLabModule::onCompareTick);
    compareTimer_->start();
}

QString FilterLabModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M3 16c3 0 4-10 7-10s4 10 11 10'/>"
        "<path d='M3 20h18'/>"
        "</svg>");
}

void FilterLabModule::stylePlot(QCustomPlot *plot, bool isDark) {
    const QColor bg = isDark ? QColor(QStringLiteral("#1e1e1e")) : QColor(QStringLiteral("#ffffff"));
    const QColor fg = isDark ? QColor(QStringLiteral("#d4d4d4")) : QColor(QStringLiteral("#333333"));
    const QColor grid = isDark ? QColor(QStringLiteral("#333333")) : QColor(QStringLiteral("#e5e5e5"));
    plot->setBackground(QBrush(bg));
    plot->axisRect()->setBackground(QBrush(bg));
    for (QCPAxis *ax : {plot->xAxis, plot->yAxis, plot->xAxis2, plot->yAxis2}) {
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

void FilterLabModule::applyTheme(bool isDark) {
    isDark_ = isDark;
    for (QCustomPlot *p : {magPlot_, phasePlot_, impulsePlot_, pzPlot_, comparePlot_, residualPlot_}) {
        stylePlot(p, isDark);
    }
}

void FilterLabModule::refreshSessionsAndChannels() {
    const QString prevSess = targetSessionCombo_->currentData().toString();
    targetSessionCombo_->clear();
    for (const auto &s : transportMgr_->sessions()) {
        targetSessionCombo_->addItem(s.displayName, s.id);
    }
    const int sIdx = targetSessionCombo_->findData(prevSess);
    if (sIdx >= 0) targetSessionCombo_->setCurrentIndex(sIdx);

    const QStringList uris = dataBus_->channelUris();
    auto syncCh = [&](QComboBox *cb, const QString &preferredSubstr) {
        const QString prev = cb->currentText();
        cb->clear();
        cb->addItems(uris);
        int idx = cb->findText(prev);
        if (idx < 0) {
            for (int i = 0; i < uris.size(); ++i) {
                if (uris[i].contains(preferredSubstr, Qt::CaseInsensitive)) {
                    idx = i;
                    break;
                }
            }
        }
        if (idx >= 0) cb->setCurrentIndex(idx);
    };
    syncCh(rawChanCombo_, QStringLiteral("raw"));
    syncCh(hwFiltChanCombo_, QStringLiteral("filt"));
}

void FilterLabModule::recomputeFilter() {
    dsp::FilterSpec spec;
    spec.filterClass = (classCombo_->currentIndex() == 0) ? dsp::FilterClass::FIR : dsp::FilterClass::IIR;
    spec.bandType = static_cast<dsp::FilterBandType>(bandCombo_->currentIndex());

    const int mIdx = methodCombo_->currentIndex();
    if (mIdx == 0) spec.firWindow = dsp::FirWindowType::Hamming;
    else if (mIdx == 1) spec.firWindow = dsp::FirWindowType::Hann;
    else if (mIdx == 2) spec.firWindow = dsp::FirWindowType::Blackman;
    else if (mIdx == 3) spec.firWindow = dsp::FirWindowType::Kaiser;
    else if (mIdx == 4) spec.firWindow = dsp::FirWindowType::Rectangular;
    else if (mIdx == 5) spec.iirProto = dsp::IirPrototype::Butterworth;
    else if (mIdx == 6) spec.iirProto = dsp::IirPrototype::Chebyshev1;
    else spec.iirProto = dsp::IirPrototype::BiquadRBJ;

    spec.sampleRateHz = fsSpin_->value();
    spec.cutoffLowHz = fc1Spin_->value();
    spec.cutoffHighHz = fc2Spin_->value();
    spec.order = orderSpin_->value();
    spec.kaiserBeta = paramSpin_->value();
    spec.passbandRippleDb = paramSpin_->value();
    spec.qFactor = paramSpin_->value();

    static const dsp::QuantFormat qMap[] = {
        dsp::QuantFormat::Float32, dsp::QuantFormat::Q15, dsp::QuantFormat::Q31, dsp::QuantFormat::Double
    };
    const auto qFmt = qMap[qBound(0, quantCombo_->currentIndex(), 3)];

    idealFilter_ = dsp::FilterDesigner::design(spec);
    quantFilter_ = dsp::FilterDesigner::quantize(idealFilter_, qFmt);

    if (quantFilter_.isStable) {
        stabilityLabel_->setText(QStringLiteral("STABLE  |  max|p| = %1  |  Q-shift = %2")
                                     .arg(quantFilter_.maxPoleRadius, 0, 'f', 4)
                                     .arg(quantFilter_.qPostShift));
        stabilityLabel_->setStyleSheet(QStringLiteral("color: #4ec9b0; font-weight: 600;"));
    } else {
        stabilityLabel_->setText(QStringLiteral("UNSTABLE (max|p| = %1 >= 1.0)!").arg(quantFilter_.maxPoleRadius, 0, 'f', 4));
        stabilityLabel_->setStyleSheet(QStringLiteral("color: #f44747; font-weight: 600;"));
    }

    const auto idealResp = dsp::FilterDesigner::computeFrequencyResponse(idealFilter_, 512);
    const auto quantResp = dsp::FilterDesigner::computeFrequencyResponse(quantFilter_, 512);

    auto toQVec = [](const std::vector<double> &v) {
        return QVector<double>(v.begin(), v.end());
    };

    // 1. Magnitude plot
    magPlot_->clearGraphs();
    auto *gIdeal = magPlot_->addGraph();
    gIdeal->setName(QStringLiteral("Ideal (Double)"));
    gIdeal->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 2.0));
    gIdeal->setData(toQVec(idealResp.freqHz), toQVec(idealResp.magDb));

    auto *gQuant = magPlot_->addGraph();
    gQuant->setName(QStringLiteral("Quantized (%1)").arg(quantCombo_->currentText().split(' ').first()));
    gQuant->setPen(QPen(QColor(QStringLiteral("#ce9178")), 1.6, Qt::DashLine));
    gQuant->setData(toQVec(quantResp.freqHz), toQVec(quantResp.magDb));

    magPlot_->xAxis->setRange(0.0, 0.5 * spec.sampleRateHz);
    magPlot_->yAxis->setRange(-100.0, 10.0);
    magPlot_->replot(QCustomPlot::rpQueuedReplot);

    // 2. Phase & Group Delay plot
    phasePlot_->clearGraphs();
    auto *gPhase = phasePlot_->addGraph(phasePlot_->xAxis, phasePlot_->yAxis);
    gPhase->setName(QStringLiteral("Phase (deg)"));
    gPhase->setPen(QPen(QColor(QStringLiteral("#4ec9b0")), 1.8));
    gPhase->setData(toQVec(quantResp.freqHz), toQVec(quantResp.phaseDeg));

    auto *gGd = phasePlot_->addGraph(phasePlot_->xAxis, phasePlot_->yAxis2);
    gGd->setName(QStringLiteral("Group Delay"));
    gGd->setPen(QPen(QColor(QStringLiteral("#c586c0")), 1.6));
    gGd->setData(toQVec(quantResp.freqHz), toQVec(quantResp.groupDelaySamples));

    phasePlot_->rescaleAxes();
    phasePlot_->replot(QCustomPlot::rpQueuedReplot);

    // 3. Impulse & Step response
    const int respLen = std::max(64, spec.order * 2);
    const auto imp = dsp::FilterDesigner::computeImpulseResponse(quantFilter_, respLen);
    const auto stp = dsp::FilterDesigner::computeStepResponse(quantFilter_, respLen);
    QVector<double> nIdx(respLen);
    for (int i = 0; i < respLen; ++i) nIdx[i] = i;

    impulsePlot_->clearGraphs();
    auto *gImp = impulsePlot_->addGraph();
    gImp->setName(QStringLiteral("Impulse h[n]"));
    gImp->setPen(QPen(QColor(QStringLiteral("#dcdcaa")), 1.8));
    gImp->setData(nIdx, toQVec(imp));

    auto *gStep = impulsePlot_->addGraph();
    gStep->setName(QStringLiteral("Step s[n]"));
    gStep->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.5, Qt::DashLine));
    gStep->setData(nIdx, toQVec(stp));

    impulsePlot_->rescaleAxes();
    impulsePlot_->replot(QCustomPlot::rpQueuedReplot);

    // 4. Z-Plane Pole-Zero plot
    pzPlot_->clearPlottables();
    auto *unitCircle = new QCPCurve(pzPlot_->xAxis, pzPlot_->yAxis);
    unitCircle->setName(QStringLiteral("Unit Circle"));
    unitCircle->setPen(QPen(QColor(QStringLiteral("#666666")), 1.2, Qt::DashLine));
    QVector<double> ux(181), uy(181);
    for (int i = 0; i <= 180; ++i) {
        const double ang = 2.0 * std::numbers::pi * i / 180.0;
        ux[i] = std::cos(ang);
        uy[i] = std::sin(ang);
    }
    unitCircle->setData(ux, uy);

    auto *gPoles = pzPlot_->addGraph();
    gPoles->setName(QStringLiteral("Poles (x)"));
    gPoles->setLineStyle(QCPGraph::lsNone);
    gPoles->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCross, QColor(QStringLiteral("#f44747")), 9));
    QVector<double> px, py;
    for (const auto &p : quantFilter_.poles) { px.push_back(p.real()); py.push_back(p.imag()); }
    gPoles->setData(px, py);

    auto *gZeros = pzPlot_->addGraph();
    gZeros->setName(QStringLiteral("Zeros (o)"));
    gZeros->setLineStyle(QCPGraph::lsNone);
    gZeros->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, QColor(QStringLiteral("#4ec9b0")), 8));
    QVector<double> zx, zy;
    for (const auto &z : quantFilter_.zeros) { zx.push_back(z.real()); zy.push_back(z.imag()); }
    gZeros->setData(zx, zy);

    pzPlot_->xAxis->setRange(-1.35, 1.35);
    pzPlot_->yAxis->setRange(-1.35, 1.35);
    pzPlot_->replot(QCustomPlot::rpQueuedReplot);

    // 5. CMSIS-DSP Code & Control Packet Preview
    codeEditor_->setPlainText(QString::fromStdString(dsp::FilterDesigner::generateCmsisCode(quantFilter_)));
    QByteArray jsonPkt;
    if (quantFilter_.spec.filterClass == dsp::FilterClass::FIR) {
        jsonPkt = EmbeddedControlProtocol::makeFirFilterJson(0, spec.sampleRateHz, quantFilter_.firTaps);
    } else {
        jsonPkt = EmbeddedControlProtocol::makeIirSosJson(0, spec.sampleRateHz, quantFilter_.sos);
    }
    protoPreview_->setPlainText(QString::fromUtf8(jsonPkt));
}

void FilterLabModule::onPushToMcu() {
    const QString sid = targetSessionCombo_->currentData().toString();
    if (sid.isEmpty()) return;

    QByteArray pkt;
    if (protoFormatCombo_->currentIndex() == 1 && quantFilter_.spec.filterClass == dsp::FilterClass::FIR) {
        std::vector<float> tapsF(quantFilter_.firTaps.begin(), quantFilter_.firTaps.end());
        pkt = EmbeddedControlProtocol::makeFirFilterBinary(txSeq_++, 0, tapsF);
    } else if (quantFilter_.spec.filterClass == dsp::FilterClass::FIR) {
        pkt = EmbeddedControlProtocol::makeFirFilterJson(0, quantFilter_.spec.sampleRateHz, quantFilter_.firTaps);
    } else {
        pkt = EmbeddedControlProtocol::makeIirSosJson(0, quantFilter_.spec.sampleRateHz, quantFilter_.sos);
    }
    transportMgr_->sendToTransport(sid, pkt);
}

void FilterLabModule::onToggleRemoteBypass(bool bypassed) {
    bypassBtn_->setText(bypassed ? QStringLiteral("Remote Filter: BYPASSED")
                                 : QStringLiteral("Remote Filter: ACTIVE"));
    const QString sid = targetSessionCombo_->currentData().toString();
    if (!sid.isEmpty()) {
        transportMgr_->sendToTransport(sid, EmbeddedControlProtocol::makeFilterBypassJson(0, bypassed));
    }
}

void FilterLabModule::onCompareTick() {
    if (!comparePlot_->isVisible()) return;
    const QString rawUri = rawChanCombo_->currentText();
    const QString hwUri = hwFiltChanCombo_->currentText();
    if (rawUri.isEmpty()) return;

    const auto rawPts = dataBus_->snapshot(rawUri, 1200, 6.0);
    if (rawPts.size() < 4) return;

    QVector<double> tRaw, yRaw;
    std::vector<double> rawVals;
    tRaw.reserve(static_cast<qsizetype>(rawPts.size()));
    yRaw.reserve(static_cast<qsizetype>(rawPts.size()));
    rawVals.reserve(rawPts.size());

    double rawPower = 0.0;
    for (const auto &p : rawPts) {
        tRaw.push_back(p.timestampSec);
        yRaw.push_back(p.value);
        rawVals.push_back(p.value);
        rawPower += p.value * p.value;
    }

    const auto idealOut = dsp::FilterDesigner::applyFilter(quantFilter_, rawVals);
    QVector<double> yIdeal(idealOut.begin(), idealOut.end());

    comparePlot_->clearGraphs();
    auto *gRaw = comparePlot_->addGraph();
    gRaw->setName(QStringLiteral("Raw (%1)").arg(rawUri));
    gRaw->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.2));
    gRaw->setData(tRaw, yRaw, true);

    const auto hwPts = hwUri.isEmpty() ? std::vector<SamplePoint>{} : dataBus_->snapshot(hwUri, 1200, 6.0);
    QVector<double> tHw, yHw;
    double hwPower = 0.0;
    for (const auto &p : hwPts) {
        tHw.push_back(p.timestampSec);
        yHw.push_back(p.value);
        hwPower += p.value * p.value;
    }
    if (!tHw.isEmpty()) {
        auto *gHw = comparePlot_->addGraph();
        gHw->setName(QStringLiteral("HW Filtered (%1)").arg(hwUri));
        gHw->setPen(QPen(QColor(QStringLiteral("#4ec9b0")), 2.0));
        gHw->setData(tHw, yHw, true);
    }

    if (overlayIdealCheck_->isChecked()) {
        auto *gId = comparePlot_->addGraph();
        gId->setName(QStringLiteral("Host Ideal Reference"));
        gId->setPen(QPen(QColor(QStringLiteral("#ce9178")), 1.6, Qt::DashLine));
        gId->setData(tRaw, yIdeal, true);
    }

    comparePlot_->rescaleAxes();
    comparePlot_->replot(QCustomPlot::rpQueuedReplot);

    // Residual plot (HW Filtered - Host Ideal or Raw - Host Ideal)
    residualPlot_->clearGraphs();
    auto *gRes = residualPlot_->addGraph();
    gRes->setName(QStringLiteral("Residual"));
    gRes->setPen(QPen(QColor(QStringLiteral("#c586c0")), 1.5));

    const std::size_t nCmp = !yHw.isEmpty() ? std::min<std::size_t>(static_cast<std::size_t>(yHw.size()), idealOut.size())
                                            : idealOut.size();
    QVector<double> tRes(static_cast<qsizetype>(nCmp)), yRes(static_cast<qsizetype>(nCmp));
    double errPower = 0.0;
    for (std::size_t i = 0; i < nCmp; ++i) {
        tRes[static_cast<qsizetype>(i)] = tRaw[static_cast<qsizetype>(i)];
        const double diff = !yHw.isEmpty() ? (yHw[static_cast<qsizetype>(i)] - idealOut[i])
                                           : (rawVals[i] - idealOut[i]);
        yRes[static_cast<qsizetype>(i)] = diff;
        errPower += diff * diff;
    }
    gRes->setData(tRes, yRes, true);
    residualPlot_->rescaleAxes();
    residualPlot_->replot(QCustomPlot::rpQueuedReplot);

    const double rawRms = std::sqrt(rawPower / static_cast<double>(rawPts.size()));
    const double hwRms = hwPts.empty() ? 0.0 : std::sqrt(hwPower / static_cast<double>(hwPts.size()));
    const double errRms = (nCmp > 0) ? std::sqrt(errPower / static_cast<double>(nCmp)) : 0.0;
    compareStatsLabel_->setText(QStringLiteral("Raw RMS: %1   |   HW Filtered RMS: %2   |   Residual RMS: %3")
                                    .arg(rawRms, 0, 'f', 4)
                                    .arg(hwRms, 0, 'f', 4)
                                    .arg(errRms, 0, 'f', 4));
}

} // namespace emb
