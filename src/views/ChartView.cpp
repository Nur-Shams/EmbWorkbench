#include "views/ChartView.h"

#include "qcustomplot.h"

#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QTextStream>
#include <QVBoxLayout>
#include <cmath>

namespace emb {

ChartModule::ChartModule(DataBus *dataBus, QWidget *parent)
    : QObject(parent), dataBus_(dataBus) {
    // ---- Side Bar: Scrollable Channels + Trigger + Math + Export ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(6, 6, 6, 6);
    sbLayout->setSpacing(6);

    auto *sbTitle = new QLabel(QStringLiteral("DATABUS CHANNELS"), sbInner);
    sbTitle->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 600; color: #9e9e9e;"));
    sbLayout->addWidget(sbTitle);

    channelList_ = new QListWidget(sbInner);
    channelList_->setMinimumHeight(140);
    sbLayout->addWidget(channelList_, 1);

    // Display Mode
    auto *modeGroup = new QGroupBox(QStringLiteral("Plot Mode && Window"), sbInner);
    auto *modeForm = new QFormLayout(modeGroup);
    modeForm->setSpacing(6);

    modeCombo_ = new QComboBox(modeGroup);
    modeCombo_->addItems({QStringLiteral("Rolling Strip Chart"),
                          QStringLiteral("Triggered Oscilloscope"),
                          QStringLiteral("X-Y Phase Plot (Ch0 vs Ch1)")});
    modeForm->addRow(QStringLiteral("Mode:"), modeCombo_);

    windowCombo_ = new QComboBox(modeGroup);
    windowCombo_->addItem(QStringLiteral("2 sec"), 2.0);
    windowCombo_->addItem(QStringLiteral("5 sec"), 5.0);
    windowCombo_->addItem(QStringLiteral("10 sec"), 10.0);
    windowCombo_->addItem(QStringLiteral("30 sec"), 30.0);
    windowCombo_->addItem(QStringLiteral("All Buffered"), 0.0);
    windowCombo_->setCurrentIndex(2);
    modeForm->addRow(QStringLiteral("Window:"), windowCombo_);

    autoScaleYCheck_ = new QCheckBox(QStringLiteral("Auto-scale Y Axis"), modeGroup);
    autoScaleYCheck_->setChecked(true);
    modeForm->addRow(autoScaleYCheck_);

    cursorsCheck_ = new QCheckBox(QStringLiteral("A/B Cursors (Click Plot)"), modeGroup);
    modeForm->addRow(cursorsCheck_);
    sbLayout->addWidget(modeGroup);

    // Oscilloscope Trigger
    auto *trigGroup = new QGroupBox(QStringLiteral("Oscilloscope Trigger"), sbInner);
    auto *trigForm = new QFormLayout(trigGroup);
    trigForm->setSpacing(5);
    triggerChanCombo_ = new QComboBox(trigGroup);
    triggerEdgeCombo_ = new QComboBox(trigGroup);
    triggerEdgeCombo_->addItems({QStringLiteral("Rising Edge"), QStringLiteral("Falling Edge")});
    triggerLevelSpin_ = new QDoubleSpinBox(trigGroup);
    triggerLevelSpin_->setRange(-1e6, 1e6);
    triggerLevelSpin_->setDecimals(3);
    triggerLevelSpin_->setValue(0.0);
    trigForm->addRow(QStringLiteral("Source:"), triggerChanCombo_);
    trigForm->addRow(QStringLiteral("Slope:"), triggerEdgeCombo_);
    trigForm->addRow(QStringLiteral("Level:"), triggerLevelSpin_);
    sbLayout->addWidget(trigGroup);

    // Math Channels
    auto *mathGroup = new QGroupBox(QStringLiteral("Math Channel"), sbInner);
    auto *mathLayout = new QVBoxLayout(mathGroup);
    mathLayout->setSpacing(5);
    mathACombo_ = new QComboBox(mathGroup);
    mathOpCombo_ = new QComboBox(mathGroup);
    mathOpCombo_->addItems({QStringLiteral("A - B (Residual)"), QStringLiteral("A + B"),
                            QStringLiteral("A * B"), QStringLiteral("|A| (Rectify)")});
    mathBCombo_ = new QComboBox(mathGroup);
    auto *addMathBtn = new QPushButton(QStringLiteral("Add Math Channel"), mathGroup);
    addMathBtn->setProperty("secondary", true);
    mathLayout->addWidget(mathACombo_);
    mathLayout->addWidget(mathOpCombo_);
    mathLayout->addWidget(mathBCombo_);
    mathLayout->addWidget(addMathBtn);
    sbLayout->addWidget(mathGroup);

    // Actions
    auto *actRow = new QHBoxLayout();
    pauseBtn_ = new QPushButton(QStringLiteral("Pause"), sbInner);
    pauseBtn_->setCheckable(true);
    pauseBtn_->setProperty("secondary", true);
    auto *clearBtn = new QPushButton(QStringLiteral("Clear"), sbInner);
    clearBtn->setProperty("secondary", true);
    actRow->addWidget(pauseBtn_);
    actRow->addWidget(clearBtn);
    sbLayout->addLayout(actRow);

    auto *exportRow = new QHBoxLayout();
    auto *pngBtn = new QPushButton(QStringLiteral("Save PNG"), sbInner);
    pngBtn->setProperty("secondary", true);
    auto *csvBtn = new QPushButton(QStringLiteral("Export CSV"), sbInner);
    csvBtn->setProperty("secondary", true);
    exportRow->addWidget(pngBtn);
    exportRow->addWidget(csvBtn);
    sbLayout->addLayout(exportRow);

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main Workspace: Real-Time QCustomPlot ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(6);

    auto *topInfo = new QHBoxLayout();
    auto *titleLbl = new QLabel(QStringLiteral("Universal Multi-Interface Plotter & Oscilloscope"), mainView_);
    titleLbl->setStyleSheet(QStringLiteral("font-weight: 600;"));
    deltaReadout_ = new QLabel(QString(), mainView_);
    deltaReadout_->setStyleSheet(QStringLiteral("color: #4ec9b0; font-weight: 600;"));
    cursorReadout_ = new QLabel(QStringLiteral("Cursor: —"), mainView_);
    cursorReadout_->setStyleSheet(QStringLiteral("color: #9e9e9e;"));
    topInfo->addWidget(titleLbl);
    topInfo->addSpacing(16);
    topInfo->addWidget(deltaReadout_);
    topInfo->addStretch();
    topInfo->addWidget(cursorReadout_);
    mainLayout->addLayout(topInfo);

    plot_ = new QCustomPlot(mainView_);
    plot_->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);
    plot_->setPlottingHint(QCP::phFastPolylines, true);
    plot_->setPlottingHint(QCP::phCacheLabels, true);
    plot_->setNotAntialiasedElements(QCP::aePlottables | QCP::aeGrid | QCP::aeSubGrid);
    plot_->setNoAntialiasingOnDrag(true);
    plot_->legend->setVisible(true);
    plot_->xAxis->setLabel(QStringLiteral("Time (s)"));
    plot_->yAxis->setLabel(QStringLiteral("Amplitude"));
    mainLayout->addWidget(plot_, 1);

    xyCurve_ = new QCPCurve(plot_->xAxis, plot_->yAxis);
    xyCurve_->setName(QStringLiteral("X-Y Trajectory"));
    xyCurve_->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.6));
    xyCurve_->setVisible(false);

    cursorLineA_ = new QCPItemStraightLine(plot_);
    cursorLineA_->setPen(QPen(QColor(QStringLiteral("#dcdcaa")), 1.3, Qt::DashLine));
    cursorLineA_->setVisible(false);

    cursorLineB_ = new QCPItemStraightLine(plot_);
    cursorLineB_->setPen(QPen(QColor(QStringLiteral("#c586c0")), 1.3, Qt::DashLine));
    cursorLineB_->setVisible(false);

    setupPlotStyling(true);

    connect(plot_, &QCustomPlot::mouseMove, this, [this](QMouseEvent *ev) {
        const double x = plot_->xAxis->pixelToCoord(ev->position().x());
        const double y = plot_->yAxis->pixelToCoord(ev->position().y());
        cursorReadout_->setText(QStringLiteral("x = %1   |   y = %2").arg(x, 0, 'f', 3).arg(y, 0, 'f', 4));
    });

    connect(plot_, &QCustomPlot::mousePress, this, [this](QMouseEvent *ev) {
        if (!cursorsCheck_->isChecked() || ev->button() != Qt::LeftButton) return;
        const double x = plot_->xAxis->pixelToCoord(ev->position().x());
        if (!nextClickSetsB_) {
            cursorAX_ = x;
            cursorLineA_->point1->setCoords(x, 0.0);
            cursorLineA_->point2->setCoords(x, 1.0);
            cursorLineA_->setVisible(true);
        } else {
            cursorBX_ = x;
            cursorLineB_->point1->setCoords(x, 0.0);
            cursorLineB_->point2->setCoords(x, 1.0);
            cursorLineB_->setVisible(true);
        }
        nextClickSetsB_ = !nextClickSetsB_;
        updateCursorsReadout();
        plot_->replot(QCustomPlot::rpQueuedReplot);
    });

    connect(cursorsCheck_, &QCheckBox::toggled, this, [this](bool on) {
        cursorLineA_->setVisible(on && cursorAX_ != 0.0);
        cursorLineB_->setVisible(on && cursorBX_ != 0.0);
        if (!on) deltaReadout_->clear();
        else updateCursorsReadout();
        plot_->replot(QCustomPlot::rpQueuedReplot);
    });

    connect(clearBtn, &QPushButton::clicked, this, &ChartModule::onClearPlot);
    connect(pngBtn, &QPushButton::clicked, this, &ChartModule::onExportPng);
    connect(csvBtn, &QPushButton::clicked, this, &ChartModule::onExportCsv);
    connect(addMathBtn, &QPushButton::clicked, this, &ChartModule::onAddMathChannel);
    connect(pauseBtn_, &QPushButton::toggled, this, [this](bool paused) {
        pauseBtn_->setText(paused ? QStringLiteral("Resume") : QStringLiteral("Pause"));
    });

    connect(dataBus_, &DataBus::channelAdded, this, &ChartModule::onChannelAdded);
    connect(dataBus_, &DataBus::channelsCleared, this, &ChartModule::onChannelsCleared);

    for (const QString &uri : dataBus_->channelUris()) {
        onChannelAdded(uri);
    }

    renderTimer_ = new QTimer(this);
    renderTimer_->setTimerType(Qt::PreciseTimer);
    renderTimer_->setInterval(16); // Smooth 60 FPS UI render loop
    connect(renderTimer_, &QTimer::timeout, this, &ChartModule::onRenderTick);
    renderTimer_->start();
}

QString ChartModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M3 3v18h18'/>"
        "<path d='M7 14l4-4 3 3 6-7'/>"
        "</svg>");
}

QColor ChartModule::colorForIndex(int index) const {
    static const QList<QColor> palette = {
        QColor(QStringLiteral("#4fc1ff")),
        QColor(QStringLiteral("#4ec9b0")),
        QColor(QStringLiteral("#ce9178")),
        QColor(QStringLiteral("#c586c0")),
        QColor(QStringLiteral("#dcdcaa")),
        QColor(QStringLiteral("#f44747")),
        QColor(QStringLiteral("#9cdcfe")),
        QColor(QStringLiteral("#b5cea8"))
    };
    return palette.at(index % palette.size());
}

void ChartModule::setupPlotStyling(bool isDark) {
    isDarkTheme_ = isDark;
    const QColor bg = isDark ? QColor(QStringLiteral("#1e1e1e")) : QColor(QStringLiteral("#ffffff"));
    const QColor fg = isDark ? QColor(QStringLiteral("#d4d4d4")) : QColor(QStringLiteral("#333333"));
    const QColor grid = isDark ? QColor(QStringLiteral("#333333")) : QColor(QStringLiteral("#e5e5e5"));
    const QColor subGrid = isDark ? QColor(QStringLiteral("#262626")) : QColor(QStringLiteral("#f2f2f2"));

    plot_->setBackground(QBrush(bg));
    plot_->axisRect()->setBackground(QBrush(bg));

    auto styleAxis = [&](QCPAxis *axis) {
        axis->setBasePen(QPen(fg, 1));
        axis->setTickPen(QPen(fg, 1));
        axis->setSubTickPen(QPen(grid, 1));
        axis->setTickLabelColor(fg);
        axis->setLabelColor(fg);
        axis->grid()->setPen(QPen(grid, 1, Qt::SolidLine));
        axis->grid()->setSubGridPen(QPen(subGrid, 1, Qt::DotLine));
        axis->grid()->setSubGridVisible(true);
    };
    styleAxis(plot_->xAxis);
    styleAxis(plot_->yAxis);
    styleAxis(plot_->xAxis2);
    styleAxis(plot_->yAxis2);

    plot_->legend->setBrush(QBrush(isDark ? QColor(37, 37, 38, 220) : QColor(255, 255, 255, 220)));
    plot_->legend->setBorderPen(QPen(grid));
    plot_->legend->setTextColor(fg);
    plot_->replot(QCustomPlot::rpQueuedReplot);
}

void ChartModule::applyTheme(bool isDark) {
    setupPlotStyling(isDark);
}

void ChartModule::updateChannelCombos() {
    const QStringList uris = dataBus_->channelUris();
    auto syncCombo = [&](QComboBox *cb) {
        const QString prev = cb->currentText();
        cb->clear();
        cb->addItems(uris);
        const int idx = cb->findText(prev);
        if (idx >= 0) cb->setCurrentIndex(idx);
    };
    syncCombo(triggerChanCombo_);
    syncCombo(mathACombo_);
    syncCombo(mathBCombo_);
}

void ChartModule::onChannelAdded(const QString &uri) {
    if (graphs_.contains(uri)) return;

    const QColor col = colorForIndex(colorCounter_++);
    QCPGraph *graph = plot_->addGraph();
    graph->setName(uri);
    graph->setPen(QPen(col, 1.5));
    graph->setAdaptiveSampling(true);
    graphs_.insert(uri, graph);

    auto *item = new QListWidgetItem(uri, channelList_);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    item->setForeground(QBrush(col));
    item->setData(Qt::UserRole, uri);
    channelItems_.insert(uri, item);

    updateChannelCombos();
}

void ChartModule::onChannelsCleared() {
    plot_->clearGraphs();
    graphs_.clear();
    channelList_->clear();
    channelItems_.clear();
    mathChannels_.clear();
    colorCounter_ = 0;
    updateChannelCombos();
    plot_->replot(QCustomPlot::rpQueuedReplot);
}

void ChartModule::onAddMathChannel() {
    const QString a = mathACombo_->currentText();
    const QString b = mathBCombo_->currentText();
    if (a.isEmpty()) return;

    const int op = mathOpCombo_->currentIndex();
    static const char *opNames[] = {"diff", "sum", "mul", "abs"};
    const QString outUri = QStringLiteral("math://%1_%2").arg(QString::fromLatin1(opNames[op])).arg(mathChannels_.size() + 1);
    mathChannels_.push_back(MathChannelDef{outUri, a, b, op});
    dataBus_->publishSample(outUri, dataBus_->elapsedSeconds(), 0.0);
}

void ChartModule::evaluateMathChannels() {
    for (const auto &def : mathChannels_) {
        const auto stA = dataBus_->channelStats(def.chA);
        const auto stB = dataBus_->channelStats(def.chB);
        if (stA.totalSamples == 0) continue;
        double res = 0.0;
        switch (def.opIndex) {
        case 0: res = stA.latestValue - stB.latestValue; break;
        case 1: res = stA.latestValue + stB.latestValue; break;
        case 2: res = stA.latestValue * stB.latestValue; break;
        case 3: res = std::abs(stA.latestValue); break;
        }
        dataBus_->publishSample(def.outUri, stA.latestTimestampSec, res);
    }
}

void ChartModule::updateCursorsReadout() {
    if (!cursorsCheck_->isChecked()) return;
    if (cursorLineA_->visible() && cursorLineB_->visible()) {
        const double dt = std::abs(cursorBX_ - cursorAX_);
        const double freq = (dt > 1e-9) ? (1.0 / dt) : 0.0;
        deltaReadout_->setText(QStringLiteral("Δt = %1 s  |  f = %2 Hz")
                                   .arg(dt, 0, 'f', 4)
                                   .arg(freq, 0, 'f', 2));
    } else if (cursorLineA_->visible()) {
        deltaReadout_->setText(QStringLiteral("Cursor A = %1 s (click for B)").arg(cursorAX_, 0, 'f', 4));
    }
}

void ChartModule::onRenderTick() {
    if (pauseBtn_->isChecked() || graphs_.isEmpty()) return;

    evaluateMathChannels();
    if (!plot_->isVisible()) return;

    const int mode = modeCombo_->currentIndex();
    const double windowSec = windowCombo_->currentData().toDouble();

    // ---- X-Y Phase Mode ----
    if (mode == 2) {
        QStringList checkedUris;
        for (auto it = channelItems_.constBegin(); it != channelItems_.constEnd(); ++it) {
            if (it.value()->checkState() == Qt::Checked) checkedUris.append(it.key());
        }
        for (auto *g : graphs_) g->setVisible(false);
        xyCurve_->setVisible(true);

        if (checkedUris.size() >= 2) {
            const auto ptsX = dataBus_->snapshot(checkedUris[0], 1500, windowSec > 0 ? windowSec : 10.0);
            const auto ptsY = dataBus_->snapshot(checkedUris[1], 1500, windowSec > 0 ? windowSec : 10.0);
            const std::size_t n = std::min(ptsX.size(), ptsY.size());
            QVector<double> xs, ys;
            xs.reserve(static_cast<qsizetype>(n));
            ys.reserve(static_cast<qsizetype>(n));
            for (std::size_t i = 0; i < n; ++i) {
                xs.push_back(ptsX[i].value);
                ys.push_back(ptsY[i].value);
            }
            xyCurve_->setData(xs, ys);
            plot_->xAxis->setLabel(checkedUris[0]);
            plot_->yAxis->setLabel(checkedUris[1]);
            if (autoScaleYCheck_->isChecked() && n > 0) {
                plot_->rescaleAxes();
            }
        }
        plot_->replot(QCustomPlot::rpQueuedReplot);
        return;
    }

    xyCurve_->setVisible(false);
    plot_->xAxis->setLabel(mode == 1 ? QStringLiteral("Trigger Offset (s)") : QStringLiteral("Time (s)"));
    plot_->yAxis->setLabel(QStringLiteral("Amplitude"));

    // ---- Triggered Oscilloscope Mode: find most recent trigger crossing ----
    double triggerTime = 0.0;
    bool triggerFound = false;
    if (mode == 1) {
        const QString trigUri = triggerChanCombo_->currentText();
        const double level = triggerLevelSpin_->value();
        const bool rising = (triggerEdgeCombo_->currentIndex() == 0);
        const auto tPts = dataBus_->snapshot(trigUri, 2000, windowSec > 0 ? windowSec : 5.0);
        if (tPts.size() >= 2) {
            for (std::size_t i = tPts.size() - 1; i >= 1; --i) {
                const double y0 = tPts[i - 1].value;
                const double y1 = tPts[i].value;
                const bool crossed = rising ? (y0 < level && y1 >= level) : (y0 > level && y1 <= level);
                if (crossed) {
                    const double frac = (std::abs(y1 - y0) > 1e-12) ? ((level - y0) / (y1 - y0)) : 0.0;
                    triggerTime = tPts[i - 1].timestampSec + frac * (tPts[i].timestampSec - tPts[i - 1].timestampSec);
                    triggerFound = true;
                    break;
                }
            }
        }
    }

    double latestX = -1.0;
    double earliestX = 1e30;
    double minY = 1e30;
    double maxY = -1e30;
    bool hasAnyPoint = false;

    const bool updateSidebarText = ((++sidebarUpdateDivider_ % 12) == 0);
    const std::size_t maxSnapPts = static_cast<std::size_t>(qBound(300, plot_->width() * 2, 1600));

    for (auto it = graphs_.constBegin(); it != graphs_.constEnd(); ++it) {
        const QString &uri = it.key();
        QCPGraph *graph = it.value();
        QListWidgetItem *item = channelItems_.value(uri);

        const bool visible = item && item->checkState() == Qt::Checked;
        graph->setVisible(visible);

        if (updateSidebarText && item && channelList_->isVisible()) {
            const auto st = dataBus_->channelStats(uri);
            item->setText(QStringLiteral("%1\n  %2  (%3 Hz)")
                              .arg(uri)
                              .arg(st.latestValue, 0, 'f', 3)
                              .arg(st.sampleRateHz, 0, 'f', 0));
        }

        if (!visible) continue;

        const auto pts = dataBus_->snapshot(uri, maxSnapPts, windowSec);
        if (pts.empty()) continue;

        QVector<double> xs, ys;
        xs.reserve(static_cast<qsizetype>(pts.size()));
        ys.reserve(static_cast<qsizetype>(pts.size()));
        for (const auto &p : pts) {
            const double xVal = (mode == 1 && triggerFound) ? (p.timestampSec - triggerTime) : p.timestampSec;
            xs.push_back(xVal);
            ys.push_back(p.value);
            if (xVal > latestX) latestX = xVal;
            if (xVal < earliestX) earliestX = xVal;
            if (p.value < minY) minY = p.value;
            if (p.value > maxY) maxY = p.value;
        }
        graph->setData(xs, ys, true);
        hasAnyPoint = true;
    }

    if (hasAnyPoint) {
        if (mode == 1 && triggerFound) {
            const double span = (windowSec > 0.0) ? std::min(windowSec, 2.0) : 1.0;
            plot_->xAxis->setRange(-span * 0.5, span * 0.5);
        } else if (windowSec > 0.0) {
            plot_->xAxis->setRange(std::max(0.0, latestX - windowSec), std::max(windowSec, latestX));
        } else if (latestX > earliestX) {
            plot_->xAxis->setRange(earliestX, latestX);
        }

        if (autoScaleYCheck_->isChecked() && maxY >= minY) {
            const double pad = std::max(0.1, (maxY - minY) * 0.12);
            plot_->yAxis->setRange(minY - pad, maxY + pad);
        }
    }

    plot_->replot(QCustomPlot::rpQueuedReplot);
}

void ChartModule::onClearPlot() {
    dataBus_->clearAllData();
    for (auto *g : graphs_) g->data()->clear();
    xyCurve_->data()->clear();
    plot_->replot(QCustomPlot::rpQueuedReplot);
}

void ChartModule::onExportPng() {
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Export Chart Image"), QStringLiteral("chart.png"),
        QStringLiteral("PNG Image (*.png)"));
    if (!path.isEmpty()) plot_->savePng(path, 1600, 900);
}

void ChartModule::onExportCsv() {
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Export DataBus Channels to CSV"), QStringLiteral("telemetry.csv"),
        QStringLiteral("CSV Files (*.csv)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream ts(&file);
    ts << "channel,timestamp_sec,value\n";
    for (const QString &uri : dataBus_->channelUris()) {
        const auto pts = dataBus_->snapshot(uri, 0, 0.0);
        for (const auto &p : pts) {
            ts << uri << ',' << QString::number(p.timestampSec, 'f', 6)
               << ',' << QString::number(p.value, 'g', 9) << '\n';
        }
    }
}

} // namespace emb
