#include "views/FilterLabView.h"

#include "core/EmbeddedControlProtocol.h"

#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace emb {

namespace {
QList<QPointF> makePoints(const std::vector<double> &xs, const std::vector<double> &ys) {
    const std::size_t n = std::min(xs.size(), ys.size());
    QList<QPointF> pts;
    pts.reserve(static_cast<qsizetype>(n));
    for (std::size_t i = 0; i < n; ++i) {
        if (std::isfinite(xs[i]) && std::isfinite(ys[i])) {
            pts.append(QPointF(xs[i], ys[i]));
        }
    }
    return pts;
}

void autoRangeY(const QList<QPointF> &pts, double &minY, double &maxY, bool &hasData) {
    for (const auto &pt : pts) {
        if (!hasData) {
            minY = maxY = pt.y();
            hasData = true;
        } else {
            minY = std::min(minY, pt.y());
            maxY = std::max(maxY, pt.y());
        }
    }
}
} // namespace

FilterLabModule::FilterLabModule(DataBus *dataBus,
                                 TransportManager *transportMgr,
                                 AppSettings *settings,
                                 QWidget *parent)
    : QObject(parent), dataBus_(dataBus), transportMgr_(transportMgr), settings_(settings) {
    // ---- Side Bar: Filter Spec + Remote MCU Sync ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(8, 8, 8, 8);
    sbLayout->setSpacing(6);

    auto *specGrp = new QGroupBox(QStringLiteral("Filter Specification"), sbInner);
    auto *form = new QFormLayout(specGrp);
    form->setSpacing(5);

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
    mcuForm->setSpacing(5);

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
    mainLayout->setContentsMargins(6, 6, 6, 6);

    auto *tabs = new QTabWidget(mainView_);

    // Tab 1: 2x2 Filter Response Grid (Qt6::Charts)
    auto *respPage = new QWidget(tabs);
    auto *grid = new QGridLayout(respPage);
    grid->setContentsMargins(4, 4, 4, 4);
    grid->setSpacing(6);

    // 1) Magnitude
    magPane_ = createChartPane(respPage, QStringLiteral("Frequency (Hz)"), QStringLiteral("Magnitude (dB)"));
    magIdealSeries_ = new QLineSeries(magPane_.chart);
    magIdealSeries_->setName(QStringLiteral("Ideal (Double)"));
    magIdealSeries_->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.8));
    magPane_.chart->addSeries(magIdealSeries_);
    magIdealSeries_->attachAxis(magPane_.axisX);
    magIdealSeries_->attachAxis(magPane_.axisY);

    magQuantSeries_ = new QLineSeries(magPane_.chart);
    magQuantSeries_->setName(QStringLiteral("Quantized"));
    magQuantSeries_->setPen(QPen(QColor(QStringLiteral("#ce9178")), 1.5, Qt::DashLine));
    magPane_.chart->addSeries(magQuantSeries_);
    magQuantSeries_->attachAxis(magPane_.axisX);
    magQuantSeries_->attachAxis(magPane_.axisY);

    // 2) Phase & Group Delay
    phasePane_ = createChartPane(respPage, QStringLiteral("Frequency (Hz)"),
                                 QStringLiteral("Phase (deg)"), QStringLiteral("Group Delay (samp)"));
    phaseSeries_ = new QLineSeries(phasePane_.chart);
    phaseSeries_->setName(QStringLiteral("Phase (deg)"));
    phaseSeries_->setPen(QPen(QColor(QStringLiteral("#4ec9b0")), 1.6));
    phasePane_.chart->addSeries(phaseSeries_);
    phaseSeries_->attachAxis(phasePane_.axisX);
    phaseSeries_->attachAxis(phasePane_.axisY);

    gdSeries_ = new QLineSeries(phasePane_.chart);
    gdSeries_->setName(QStringLiteral("Group Delay"));
    gdSeries_->setPen(QPen(QColor(QStringLiteral("#c586c0")), 1.5));
    phasePane_.chart->addSeries(gdSeries_);
    gdSeries_->attachAxis(phasePane_.axisX);
    gdSeries_->attachAxis(phasePane_.axisY2);

    // 3) Impulse & Step
    impulsePane_ = createChartPane(respPage, QStringLiteral("Sample Index (n)"), QStringLiteral("Amplitude"));
    impulseSeries_ = new QLineSeries(impulsePane_.chart);
    impulseSeries_->setName(QStringLiteral("Impulse h[n]"));
    impulseSeries_->setPen(QPen(QColor(QStringLiteral("#dcdcaa")), 1.6));
    impulsePane_.chart->addSeries(impulseSeries_);
    impulseSeries_->attachAxis(impulsePane_.axisX);
    impulseSeries_->attachAxis(impulsePane_.axisY);

    stepSeries_ = new QLineSeries(impulsePane_.chart);
    stepSeries_->setName(QStringLiteral("Step s[n]"));
    stepSeries_->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.4, Qt::DashLine));
    impulsePane_.chart->addSeries(stepSeries_);
    stepSeries_->attachAxis(impulsePane_.axisX);
    stepSeries_->attachAxis(impulsePane_.axisY);

    // 4) Z-Plane Pole-Zero
    pzPane_ = createChartPane(respPage, QStringLiteral("Real(z)"), QStringLiteral("Imag(z)"));
    unitCircleSeries_ = new QLineSeries(pzPane_.chart);
    unitCircleSeries_->setName(QStringLiteral("Unit Circle"));
    unitCircleSeries_->setPen(QPen(QColor(QStringLiteral("#6a737d")), 1.1, Qt::DashLine));
    {
        QList<QPointF> circlePts;
        circlePts.reserve(181);
        for (int i = 0; i <= 180; ++i) {
            const double ang = 2.0 * std::numbers::pi * i / 180.0;
            circlePts.append(QPointF(std::cos(ang), std::sin(ang)));
        }
        unitCircleSeries_->replace(circlePts);
    }
    pzPane_.chart->addSeries(unitCircleSeries_);
    unitCircleSeries_->attachAxis(pzPane_.axisX);
    unitCircleSeries_->attachAxis(pzPane_.axisY);

    polesSeries_ = new QScatterSeries(pzPane_.chart);
    polesSeries_->setName(QStringLiteral("Poles"));
    polesSeries_->setMarkerShape(QScatterSeries::MarkerShapeRectangle);
    polesSeries_->setMarkerSize(7.5);
    polesSeries_->setColor(QColor(QStringLiteral("#f44747")));
    polesSeries_->setBorderColor(QColor(QStringLiteral("#ffffff")));
    pzPane_.chart->addSeries(polesSeries_);
    polesSeries_->attachAxis(pzPane_.axisX);
    polesSeries_->attachAxis(pzPane_.axisY);

    zerosSeries_ = new QScatterSeries(pzPane_.chart);
    zerosSeries_->setName(QStringLiteral("Zeros"));
    zerosSeries_->setMarkerShape(QScatterSeries::MarkerShapeCircle);
    zerosSeries_->setMarkerSize(8.0);
    zerosSeries_->setColor(Qt::transparent);
    zerosSeries_->setBorderColor(QColor(QStringLiteral("#4ec9b0")));
    pzPane_.chart->addSeries(zerosSeries_);
    zerosSeries_->attachAxis(pzPane_.axisX);
    zerosSeries_->attachAxis(pzPane_.axisY);

    pzPane_.axisX->setRange(-1.35, 1.35);
    pzPane_.axisY->setRange(-1.35, 1.35);

    grid->addWidget(magPane_.view, 0, 0);
    grid->addWidget(phasePane_.view, 0, 1);
    grid->addWidget(impulsePane_.view, 1, 0);
    grid->addWidget(pzPane_.view, 1, 1);
    tabs->addTab(respPage, QStringLiteral("Filter Responses && Pole-Zero"));

    // Tab 2: Raw vs Hardware Filtered Data Viewer
    auto *cmpPage = new QWidget(tabs);
    auto *cmpLayout = new QVBoxLayout(cmpPage);
    cmpLayout->setContentsMargins(4, 4, 4, 4);
    cmpLayout->setSpacing(4);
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

    comparePane_ = createChartPane(cmpPage, QStringLiteral("Time (s)"), QStringLiteral("Signal"));
    cmpRawSeries_ = new QLineSeries(comparePane_.chart);
    cmpRawSeries_->setName(QStringLiteral("Raw"));
    cmpRawSeries_->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.2));
    comparePane_.chart->addSeries(cmpRawSeries_);
    cmpRawSeries_->attachAxis(comparePane_.axisX);
    cmpRawSeries_->attachAxis(comparePane_.axisY);

    cmpHwSeries_ = new QLineSeries(comparePane_.chart);
    cmpHwSeries_->setName(QStringLiteral("HW Filtered"));
    cmpHwSeries_->setPen(QPen(QColor(QStringLiteral("#4ec9b0")), 1.9));
    comparePane_.chart->addSeries(cmpHwSeries_);
    cmpHwSeries_->attachAxis(comparePane_.axisX);
    cmpHwSeries_->attachAxis(comparePane_.axisY);

    cmpIdealSeries_ = new QLineSeries(comparePane_.chart);
    cmpIdealSeries_->setName(QStringLiteral("Host Ideal Reference"));
    cmpIdealSeries_->setPen(QPen(QColor(QStringLiteral("#ce9178")), 1.5, Qt::DashLine));
    comparePane_.chart->addSeries(cmpIdealSeries_);
    cmpIdealSeries_->attachAxis(comparePane_.axisX);
    cmpIdealSeries_->attachAxis(comparePane_.axisY);

    residualPane_ = createChartPane(cmpPage, QStringLiteral("Time (s)"), QStringLiteral("Error (HW - Ideal)"));
    residualSeries_ = new QLineSeries(residualPane_.chart);
    residualSeries_->setName(QStringLiteral("Residual"));
    residualSeries_->setPen(QPen(QColor(QStringLiteral("#c586c0")), 1.4));
    residualPane_.chart->addSeries(residualSeries_);
    residualSeries_->attachAxis(residualPane_.axisX);
    residualSeries_->attachAxis(residualPane_.axisY);

    cmpLayout->addWidget(comparePane_.view, 2);
    cmpLayout->addWidget(residualPane_.view, 1);
    tabs->addTab(cmpPage, QStringLiteral("Raw vs. Hardware Filtered Viewer"));

    // Tab 3: CMSIS-DSP C Header & Control Packet
    auto *codePage = new QWidget(tabs);
    auto *codeLayout = new QVBoxLayout(codePage);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(9);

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
    if (settings_) {
        connect(settings_, &AppSettings::settingsChanged, this, &FilterLabModule::applySettings);
    }

    applyTheme(true);
    applySettings();
    refreshSessionsAndChannels();
    recomputeFilter();

    compareTimer_ = new QTimer(this);
    compareTimer_->setInterval(80);
    connect(compareTimer_, &QTimer::timeout, this, &FilterLabModule::onCompareTick);
    compareTimer_->start();
}

FilterLabModule::ChartPane FilterLabModule::createChartPane(QWidget *parent,
                                                            const QString &xLabel,
                                                            const QString &yLabel,
                                                            const QString &y2Label) {
    ChartPane p;
    p.chart = new QChart();
    p.chart->setMargins(QMargins(4, 2, 6, 2));
    p.chart->setBackgroundRoundness(0);
    p.chart->legend()->setVisible(true);
    p.chart->legend()->setAlignment(Qt::AlignTop);
    QFont lf = p.chart->legend()->font();
    lf.setPointSize(8);
    p.chart->legend()->setFont(lf);

    QFont af;
    af.setPointSize(8);

    p.axisX = new QValueAxis(p.chart);
    p.axisX->setTitleText(xLabel);
    p.axisX->setTitleFont(af);
    p.axisX->setLabelsFont(af);
    p.axisX->setTickCount(6);
    p.chart->addAxis(p.axisX, Qt::AlignBottom);

    p.axisY = new QValueAxis(p.chart);
    p.axisY->setTitleText(yLabel);
    p.axisY->setTitleFont(af);
    p.axisY->setLabelsFont(af);
    p.axisY->setTickCount(5);
    p.chart->addAxis(p.axisY, Qt::AlignLeft);

    if (!y2Label.isEmpty()) {
        p.axisY2 = new QValueAxis(p.chart);
        p.axisY2->setTitleText(y2Label);
        p.axisY2->setTitleFont(af);
        p.axisY2->setLabelsFont(af);
        p.axisY2->setTickCount(5);
        p.chart->addAxis(p.axisY2, Qt::AlignRight);
    }

    p.view = new QChartView(p.chart, parent);
    p.view->setRubberBand(QChartView::RectangleRubberBand);
    p.view->setFrameShape(QFrame::StyledPanel);
    return p;
}

void FilterLabModule::styleChartPane(ChartPane &pane, bool isDark) {
    const QColor bg = isDark ? QColor(QStringLiteral("#1e2024")) : QColor(QStringLiteral("#ffffff"));
    const QColor fg = isDark ? QColor(QStringLiteral("#d0d4dc")) : QColor(QStringLiteral("#2a2d34"));
    const QColor grid = isDark ? QColor(QStringLiteral("#32363f")) : QColor(QStringLiteral("#e2e5ea"));

    pane.chart->setBackgroundBrush(QBrush(bg));
    pane.chart->setPlotAreaBackgroundVisible(true);
    pane.chart->setPlotAreaBackgroundBrush(QBrush(bg));
    pane.chart->legend()->setLabelColor(fg);

    auto styleAxis = [&](QValueAxis *ax) {
        if (!ax) return;
        ax->setLinePenColor(grid);
        ax->setGridLineColor(grid);
        ax->setLabelsColor(fg);
        ax->setTitleBrush(QBrush(fg));
    };
    styleAxis(pane.axisX);
    styleAxis(pane.axisY);
    styleAxis(pane.axisY2);
}

QString FilterLabModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M3 16c3 0 4-10 7-10s4 10 11 10'/>"
        "<path d='M3 20h18'/>"
        "</svg>");
}

void FilterLabModule::applyTheme(bool isDark) {
    isDark_ = isDark;
    for (ChartPane *p : {&magPane_, &phasePane_, &impulsePane_, &pzPane_, &comparePane_, &residualPane_}) {
        styleChartPane(*p, isDark);
    }
}

void FilterLabModule::applySettings() {
    const bool aa = settings_ ? settings_->chartAntialiasing() : true;
    const bool gl = settings_ ? settings_->chartOpenGl() : false;
    for (ChartPane *p : {&magPane_, &phasePane_, &impulsePane_, &pzPane_, &comparePane_, &residualPane_}) {
        if (p->view) p->view->setRenderHint(QPainter::Antialiasing, aa);
    }
    if (cmpRawSeries_) cmpRawSeries_->setUseOpenGL(gl);
    if (cmpHwSeries_) cmpHwSeries_->setUseOpenGL(gl);
    if (residualSeries_) residualSeries_->setUseOpenGL(gl);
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
        stabilityLabel_->setText(QStringLiteral("STABLE | max|p|=%1 | Q-shift=%2")
                                     .arg(quantFilter_.maxPoleRadius, 0, 'f', 4)
                                     .arg(quantFilter_.qPostShift));
        stabilityLabel_->setStyleSheet(QStringLiteral("color: #4ec9b0; font-weight: 600;"));
    } else {
        stabilityLabel_->setText(QStringLiteral("UNSTABLE (max|p|=%1 >= 1.0)!").arg(quantFilter_.maxPoleRadius, 0, 'f', 4));
        stabilityLabel_->setStyleSheet(QStringLiteral("color: #f44747; font-weight: 600;"));
    }

    const auto idealResp = dsp::FilterDesigner::computeFrequencyResponse(idealFilter_, 320);
    const auto quantResp = dsp::FilterDesigner::computeFrequencyResponse(quantFilter_, 320);

    // 1. Magnitude
    magQuantSeries_->setName(QStringLiteral("Quantized (%1)").arg(quantCombo_->currentText().split(' ').first()));
    magIdealSeries_->replace(makePoints(idealResp.freqHz, idealResp.magDb));
    magQuantSeries_->replace(makePoints(quantResp.freqHz, quantResp.magDb));
    magPane_.axisX->setRange(0.0, 0.5 * spec.sampleRateHz);
    magPane_.axisY->setRange(-100.0, 10.0);

    // 2. Phase & Group Delay
    const auto phasePts = makePoints(quantResp.freqHz, quantResp.phaseDeg);
    const auto gdPts = makePoints(quantResp.freqHz, quantResp.groupDelaySamples);
    phaseSeries_->replace(phasePts);
    gdSeries_->replace(gdPts);
    phasePane_.axisX->setRange(0.0, 0.5 * spec.sampleRateHz);
    {
        double lo = -180.0, hi = 180.0;
        bool ok = false;
        autoRangeY(phasePts, lo, hi, ok);
        if (ok) {
            const double pad = std::max(5.0, (hi - lo) * 0.08);
            phasePane_.axisY->setRange(lo - pad, hi + pad);
        }
    }
    {
        double lo = 0.0, hi = 10.0;
        bool ok = false;
        autoRangeY(gdPts, lo, hi, ok);
        if (ok) {
            const double pad = std::max(0.5, (hi - lo) * 0.1);
            phasePane_.axisY2->setRange(lo - pad, hi + pad);
        }
    }

    // 3. Impulse & Step response
    const int respLen = std::max(64, spec.order * 2);
    const auto imp = dsp::FilterDesigner::computeImpulseResponse(quantFilter_, respLen);
    const auto stp = dsp::FilterDesigner::computeStepResponse(quantFilter_, respLen);
    QList<QPointF> impPts, stpPts;
    impPts.reserve(respLen);
    stpPts.reserve(respLen);
    double yLo = 0.0, yHi = 1.0;
    bool hasImp = false;
    for (int i = 0; i < respLen; ++i) {
        impPts.append(QPointF(i, imp[static_cast<std::size_t>(i)]));
        stpPts.append(QPointF(i, stp[static_cast<std::size_t>(i)]));
    }
    autoRangeY(impPts, yLo, yHi, hasImp);
    autoRangeY(stpPts, yLo, yHi, hasImp);
    impulseSeries_->replace(impPts);
    stepSeries_->replace(stpPts);
    impulsePane_.axisX->setRange(0.0, static_cast<double>(respLen - 1));
    const double iPad = std::max(0.05, (yHi - yLo) * 0.12);
    impulsePane_.axisY->setRange(yLo - iPad, yHi + iPad);

    // 4. Z-Plane Pole-Zero
    QList<QPointF> pPts, zPts;
    pPts.reserve(static_cast<qsizetype>(quantFilter_.poles.size()));
    for (const auto &p : quantFilter_.poles) pPts.append(QPointF(p.real(), p.imag()));
    zPts.reserve(static_cast<qsizetype>(quantFilter_.zeros.size()));
    for (const auto &z : quantFilter_.zeros) zPts.append(QPointF(z.real(), z.imag()));
    polesSeries_->replace(pPts);
    zerosSeries_->replace(zPts);
    pzPane_.axisX->setRange(-1.35, 1.35);
    pzPane_.axisY->setRange(-1.35, 1.35);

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
    if (!mainView_->isVisible() || !comparePane_.view->isVisible()) return;
    const QString rawUri = rawChanCombo_->currentText();
    const QString hwUri = hwFiltChanCombo_->currentText();
    if (rawUri.isEmpty()) return;

    const auto rawPts = dataBus_->snapshot(rawUri, 600, 6.0);
    if (rawPts.size() < 4) return;

    QList<QPointF> rawList;
    std::vector<double> rawVals;
    rawList.reserve(static_cast<qsizetype>(rawPts.size()));
    rawVals.reserve(rawPts.size());

    double rawPower = 0.0;
    for (const auto &p : rawPts) {
        rawList.append(QPointF(p.timestampSec, p.value));
        rawVals.push_back(p.value);
        rawPower += p.value * p.value;
    }

    const auto idealOut = dsp::FilterDesigner::applyFilter(quantFilter_, rawVals);
    QList<QPointF> idealList;
    idealList.reserve(static_cast<qsizetype>(idealOut.size()));
    for (std::size_t i = 0; i < idealOut.size(); ++i) {
        idealList.append(QPointF(rawPts[i].timestampSec, idealOut[i]));
    }

    cmpRawSeries_->setName(QStringLiteral("Raw (%1)").arg(rawUri.section('/', -1)));
    cmpRawSeries_->replace(rawList);

    const auto hwPts = hwUri.isEmpty() ? std::vector<SamplePoint>{} : dataBus_->snapshot(hwUri, 600, 6.0);
    QList<QPointF> hwList;
    double hwPower = 0.0;
    hwList.reserve(static_cast<qsizetype>(hwPts.size()));
    for (const auto &p : hwPts) {
        hwList.append(QPointF(p.timestampSec, p.value));
        hwPower += p.value * p.value;
    }
    cmpHwSeries_->setName(hwUri.isEmpty() ? QStringLiteral("HW Filtered")
                                          : QStringLiteral("HW (%1)").arg(hwUri.section('/', -1)));
    cmpHwSeries_->replace(hwList);
    cmpHwSeries_->setVisible(!hwList.isEmpty());

    cmpIdealSeries_->replace(overlayIdealCheck_->isChecked() ? idealList : QList<QPointF>{});
    cmpIdealSeries_->setVisible(overlayIdealCheck_->isChecked());

    double cLo = 0.0, cHi = 1.0;
    bool hasC = false;
    autoRangeY(rawList, cLo, cHi, hasC);
    autoRangeY(hwList, cLo, cHi, hasC);
    if (overlayIdealCheck_->isChecked()) autoRangeY(idealList, cLo, cHi, hasC);
    comparePane_.axisX->setRange(rawPts.front().timestampSec, rawPts.back().timestampSec);
    if (hasC) {
        const double pad = std::max(0.05, (cHi - cLo) * 0.12);
        comparePane_.axisY->setRange(cLo - pad, cHi + pad);
    }

    // Residual
    const std::size_t nCmp = !hwPts.empty() ? std::min(hwPts.size(), idealOut.size()) : idealOut.size();
    QList<QPointF> resList;
    resList.reserve(static_cast<qsizetype>(nCmp));
    double errPower = 0.0;
    for (std::size_t i = 0; i < nCmp; ++i) {
        const double diff = !hwPts.empty() ? (hwPts[i].value - idealOut[i]) : (rawVals[i] - idealOut[i]);
        resList.append(QPointF(rawPts[i].timestampSec, diff));
        errPower += diff * diff;
    }
    residualSeries_->replace(resList);
    residualPane_.axisX->setRange(rawPts.front().timestampSec, rawPts.back().timestampSec);
    double rLo = -0.1, rHi = 0.1;
    bool hasR = false;
    autoRangeY(resList, rLo, rHi, hasR);
    if (hasR) {
        const double pad = std::max(0.01, (rHi - rLo) * 0.15);
        residualPane_.axisY->setRange(rLo - pad, rHi + pad);
    }

    const double rawRms = std::sqrt(rawPower / static_cast<double>(rawPts.size()));
    const double hwRms = hwPts.empty() ? 0.0 : std::sqrt(hwPower / static_cast<double>(hwPts.size()));
    const double errRms = (nCmp > 0) ? std::sqrt(errPower / static_cast<double>(nCmp)) : 0.0;
    compareStatsLabel_->setText(QStringLiteral("Raw RMS: %1   |   HW Filtered RMS: %2   |   Residual RMS: %3")
                                    .arg(rawRms, 0, 'f', 4)
                                    .arg(hwRms, 0, 'f', 4)
                                    .arg(errRms, 0, 'f', 4));
}

} // namespace emb
