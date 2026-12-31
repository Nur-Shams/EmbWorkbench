#include "views/ChartView.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QTextStream>
#include <QVBoxLayout>
#include <cmath>

namespace emb {

ChartModule::ChartModule(DataBus *dataBus, AppSettings *settings, QWidget *parent)
    : QObject(parent), dataBus_(dataBus), settings_(settings) {
    // ---- Side Bar ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(6, 6, 6, 6);
    sbLayout->setSpacing(6);

    auto *sbTitle = new QLabel(QStringLiteral("DATABUS CHANNELS"), sbInner);
    sbTitle->setStyleSheet(QStringLiteral("font-size: 8pt; font-weight: 600; color: #9ea4b0;"));
    sbLayout->addWidget(sbTitle);

    channelList_ = new QListWidget(sbInner);
    channelList_->setMinimumHeight(110);
    sbLayout->addWidget(channelList_, 1);

    // Chart Layout & Plot Mode
    auto *modeGroup = new QGroupBox(QStringLiteral("Chart Array && Mode"), sbInner);
    auto *modeForm = new QFormLayout(modeGroup);
    modeForm->setSpacing(4);

    chartArrayCombo_ = new QComboBox(modeGroup);
    chartArrayCombo_->addItems({
        QStringLiteral("1 Chart (Single)"),
        QStringLiteral("2 Charts — Horizontal"),
        QStringLiteral("2 Charts — Vertical"),
        QStringLiteral("3 Charts — Horizontal"),
        QStringLiteral("4 Charts — Grid (2x2)"),
        QStringLiteral("4 Charts — Horizontal (1x4)")
    });
    modeForm->addRow(QStringLiteral("Array:"), chartArrayCombo_);

    modeCombo_ = new QComboBox(modeGroup);
    modeCombo_->addItems({QStringLiteral("Rolling Strip Chart"),
                          QStringLiteral("Triggered Oscilloscope")});
    modeForm->addRow(QStringLiteral("Mode:"), modeCombo_);

    windowCombo_ = new QComboBox(modeGroup);
    windowCombo_->addItem(QStringLiteral("2 sec"), 2.0);
    windowCombo_->addItem(QStringLiteral("5 sec"), 5.0);
    windowCombo_->addItem(QStringLiteral("10 sec"), 10.0);
    windowCombo_->addItem(QStringLiteral("30 sec"), 30.0);
    windowCombo_->addItem(QStringLiteral("All / Static"), 0.0);
    windowCombo_->setCurrentIndex(2);
    modeForm->addRow(QStringLiteral("Window:"), windowCombo_);

    autoScaleYCheck_ = new QCheckBox(QStringLiteral("Auto-scale Y Axis"), modeGroup);
    autoScaleYCheck_->setChecked(true);
    modeForm->addRow(autoScaleYCheck_);
    sbLayout->addWidget(modeGroup);

    // Oscilloscope Trigger
    auto *trigGroup = new QGroupBox(QStringLiteral("Oscilloscope Trigger"), sbInner);
    auto *trigForm = new QFormLayout(trigGroup);
    trigForm->setSpacing(4);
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
    mathLayout->setSpacing(4);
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

    // Actions (including Load Stored CSV for static visualization!)
    auto *loadFileBtn = new QPushButton(QStringLiteral("Load CSV / Data File..."), sbInner);
    sbLayout->addWidget(loadFileBtn);

    auto *actRow = new QHBoxLayout();
    actRow->setSpacing(4);
    pauseBtn_ = new QPushButton(QStringLiteral("Pause"), sbInner);
    pauseBtn_->setCheckable(true);
    pauseBtn_->setProperty("secondary", true);
    auto *clearBtn = new QPushButton(QStringLiteral("Clear"), sbInner);
    clearBtn->setProperty("secondary", true);
    actRow->addWidget(pauseBtn_);
    actRow->addWidget(clearBtn);
    sbLayout->addLayout(actRow);

    auto *exportRow = new QHBoxLayout();
    exportRow->setSpacing(4);
    auto *pngBtn = new QPushButton(QStringLiteral("Save PNG"), sbInner);
    pngBtn->setProperty("secondary", true);
    auto *csvBtn = new QPushButton(QStringLiteral("Export CSV"), sbInner);
    csvBtn->setProperty("secondary", true);
    exportRow->addWidget(pngBtn);
    exportRow->addWidget(csvBtn);
    sbLayout->addLayout(exportRow);

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main Workspace: Multi-Chart Grid (up to 4 QChart SmartChartWidgets) ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(4);

    chartsGrid_ = new QGridLayout();
    chartsGrid_->setContentsMargins(0, 0, 0, 0);
    chartsGrid_->setSpacing(4);
    mainLayout->addLayout(chartsGrid_, 1);

    for (int i = 0; i < 4; ++i) {
        charts_[static_cast<std::size_t>(i)] = new SmartChartWidget(i, dataBus_, mainView_);
        charts_[static_cast<std::size_t>(i)]->setAutoAcceptChannels(i == 0);
    }
    rebuildChartGrid(0);

    // Signals
    connect(chartArrayCombo_, &QComboBox::currentIndexChanged, this, &ChartModule::onLayoutModeChanged);
    connect(clearBtn, &QPushButton::clicked, this, &ChartModule::onClearPlot);
    connect(loadFileBtn, &QPushButton::clicked, this, &ChartModule::onLoadStaticFile);
    connect(pngBtn, &QPushButton::clicked, this, &ChartModule::onExportPng);
    connect(csvBtn, &QPushButton::clicked, this, &ChartModule::onExportCsv);
    connect(addMathBtn, &QPushButton::clicked, this, &ChartModule::onAddMathChannel);
    connect(pauseBtn_, &QPushButton::toggled, this, [this](bool paused) {
        pauseBtn_->setText(paused ? QStringLiteral("Resume") : QStringLiteral("Pause"));
    });

    connect(channelList_, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        if (!item) return;
        const QString uri = item->data(Qt::UserRole).toString();
        charts_[0]->bindChannel(uri, item->checkState() == Qt::Checked);
    });

    connect(dataBus_, &DataBus::channelAdded, this, &ChartModule::onChannelAdded);
    connect(dataBus_, &DataBus::channelsCleared, this, &ChartModule::onChannelsCleared);
    if (settings_) {
        connect(settings_, &AppSettings::settingsChanged, this, &ChartModule::applySettings);
    }

    for (const QString &uri : dataBus_->channelUris()) {
        onChannelAdded(uri);
    }

    renderTimer_ = new QTimer(this);
    renderTimer_->setTimerType(Qt::PreciseTimer);
    connect(renderTimer_, &QTimer::timeout, this, &ChartModule::onRenderTick);

    applyTheme(true);
    applySettings();
    renderTimer_->start();
}

QString ChartModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M3 3v18h18'/>"
        "<path d='M7 14l4-4 3 3 6-7'/>"
        "</svg>");
}

void ChartModule::rebuildChartGrid(int layoutIndex) {
    for (int i = 0; i < 4; ++i) {
        chartsGrid_->removeWidget(charts_[static_cast<std::size_t>(i)]);
        charts_[static_cast<std::size_t>(i)]->hide();
    }

    switch (layoutIndex) {
    case 1: // 2 Horizontal (1x2)
        activeChartCount_ = 2;
        chartsGrid_->addWidget(charts_[0], 0, 0);
        chartsGrid_->addWidget(charts_[1], 0, 1);
        break;
    case 2: // 2 Vertical (2x1)
        activeChartCount_ = 2;
        chartsGrid_->addWidget(charts_[0], 0, 0);
        chartsGrid_->addWidget(charts_[1], 1, 0);
        break;
    case 3: // 3 Horizontal (1x3)
        activeChartCount_ = 3;
        chartsGrid_->addWidget(charts_[0], 0, 0);
        chartsGrid_->addWidget(charts_[1], 0, 1);
        chartsGrid_->addWidget(charts_[2], 0, 2);
        break;
    case 4: // 4 Grid (2x2)
        activeChartCount_ = 4;
        chartsGrid_->addWidget(charts_[0], 0, 0);
        chartsGrid_->addWidget(charts_[1], 0, 1);
        chartsGrid_->addWidget(charts_[2], 1, 0);
        chartsGrid_->addWidget(charts_[3], 1, 1);
        break;
    case 5: // 4 Horizontal (1x4)
        activeChartCount_ = 4;
        for (int i = 0; i < 4; ++i) chartsGrid_->addWidget(charts_[static_cast<std::size_t>(i)], 0, i);
        break;
    case 0:
    default: // Single
        activeChartCount_ = 1;
        chartsGrid_->addWidget(charts_[0], 0, 0);
        break;
    }

    const QStringList uris = dataBus_->channelUris();
    for (int i = 0; i < activeChartCount_; ++i) {
        auto *w = charts_[static_cast<std::size_t>(i)];
        w->show();
        w->refreshChannelMenu();
        // Auto-seed secondary charts with distinct available channels if they have none yet
        if (i > 0 && i < uris.size()) {
            w->bindChannel(uris[i], true);
        }
    }
}

void ChartModule::onLayoutModeChanged(int index) {
    rebuildChartGrid(index);
}

void ChartModule::applyTheme(bool isDark) {
    isDarkTheme_ = isDark;
    for (auto *w : charts_) {
        if (w) w->applyTheme(isDark);
    }
}

void ChartModule::applySettings() {
    if (!settings_) return;
    for (auto *w : charts_) {
        if (w) w->applyRenderSettings(settings_->chartAntialiasing(), settings_->chartOpenGl());
    }
    const int intervalMs = qMax(8, 1000 / std::max(15, settings_->chartTargetFps()));
    if (renderTimer_) {
        renderTimer_->setInterval(intervalMs);
    }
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
    if (!channelItems_.contains(uri)) {
        auto *item = new QListWidgetItem(uri, channelList_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setData(Qt::UserRole, uri);
        channelItems_.insert(uri, item);
    }
    for (auto *w : charts_) {
        if (w) w->refreshChannelMenu();
    }
    updateChannelCombos();
}

void ChartModule::onChannelsCleared() {
    channelList_->clear();
    channelItems_.clear();
    mathChannels_.clear();
    for (auto *w : charts_) {
        if (w) w->clearAssignedChannels();
    }
    updateChannelCombos();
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

void ChartModule::onRenderTick() {
    if (pauseBtn_->isChecked()) return;
    evaluateMathChannels();
    if (!mainView_->isVisible()) return;

    const bool updateSidebarText = ((++sidebarUpdateDivider_ % 12) == 0);
    if (updateSidebarText && channelList_->isVisible()) {
        for (auto it = channelItems_.constBegin(); it != channelItems_.constEnd(); ++it) {
            const auto st = dataBus_->channelStats(it.key());
            it.value()->setText(QStringLiteral("%1\n  %2  (%3 Hz)")
                                    .arg(it.key())
                                    .arg(st.latestValue, 0, 'f', 3)
                                    .arg(st.sampleRateHz, 0, 'f', 0));
        }
    }

    const bool triggered = (modeCombo_->currentIndex() == 1);
    const double windowSec = windowCombo_->currentData().toDouble();
    double triggerTime = 0.0;
    bool triggerFound = false;

    if (triggered) {
        const QString trigUri = triggerChanCombo_->currentText();
        const double level = triggerLevelSpin_->value();
        const bool rising = (triggerEdgeCombo_->currentIndex() == 0);
        const auto tPts = dataBus_->snapshot(trigUri, 1500, windowSec > 0 ? windowSec : 5.0);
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

    for (int i = 0; i < activeChartCount_; ++i) {
        charts_[static_cast<std::size_t>(i)]->updateData(
            windowSec, autoScaleYCheck_->isChecked(), triggered, triggerTime, triggerFound);
    }
}

void ChartModule::onLoadStaticFile() {
    const QString path = QFileDialog::getOpenFileName(
        mainView_, QStringLiteral("Load Stored CSV / Telemetry Data for Static Visualization"),
        QString(), QStringLiteral("Data Files (*.csv *.txt);;All Files (*)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    const QString baseName = QFileInfo(path).baseName();
    QTextStream in(&file);
    QStringList lines;
    while (!in.atEnd()) {
        const QString ln = in.readLine().trimmed();
        if (!ln.isEmpty()) lines.append(ln);
    }
    if (lines.isEmpty()) return;

    const QString first = lines.first();
    const bool isEmbCsv = first.startsWith(QStringLiteral("channel,"), Qt::CaseInsensitive);
    QHash<QString, std::vector<SamplePoint>> loaded;

    if (isEmbCsv) {
        for (int i = 1; i < lines.size(); ++i) {
            const QStringList cols = lines[i].split(QLatin1Char(','));
            if (cols.size() < 3) continue;
            bool okT = false, okV = false;
            const double t = cols[1].toDouble(&okT);
            const double v = cols[2].toDouble(&okV);
            if (okT && okV) {
                const QString uri = QStringLiteral("file://%1/%2").arg(baseName, cols[0].section("://", -1));
                loaded[uri].push_back({t, v});
            }
        }
    } else {
        // Generic multi-column CSV/TSV: optional header row, col 0 = time or index, cols 1..N = channels
        QStringList headers;
        int startRow = 0;
        const QStringList firstCols = first.split(QRegularExpression(QStringLiteral("[,;\\t\\s]+")), Qt::SkipEmptyParts);
        bool firstIsNum = false;
        if (!firstCols.isEmpty()) firstCols[0].toDouble(&firstIsNum);
        if (!firstIsNum) {
            headers = firstCols;
            startRow = 1;
        }
        int sampleIdx = 0;
        for (int r = startRow; r < lines.size(); ++r) {
            const QStringList cols = lines[r].split(QRegularExpression(QStringLiteral("[,;\\t\\s]+")), Qt::SkipEmptyParts);
            if (cols.isEmpty()) continue;
            bool ok0 = false;
            const double c0 = cols[0].toDouble(&ok0);
            if (!ok0) continue;

            if (cols.size() == 1) {
                const QString ch = QStringLiteral("file://%1/%2")
                                       .arg(baseName, headers.isEmpty() ? QStringLiteral("ch0") : headers[0]);
                loaded[ch].push_back({static_cast<double>(sampleIdx++), c0});
            } else {
                for (int c = 1; c < cols.size(); ++c) {
                    bool okV = false;
                    const double v = cols[c].toDouble(&okV);
                    if (!okV) continue;
                    const QString colName = (c < headers.size()) ? headers[c] : QStringLiteral("ch%1").arg(c - 1);
                    loaded[QStringLiteral("file://%1/%2").arg(baseName, colName)].push_back({c0, v});
                }
            }
        }
    }

    if (loaded.isEmpty()) return;

    windowCombo_->setCurrentIndex(4); // Switch to "All / Static"
    charts_[0]->clearAssignedChannels();
    for (auto it = loaded.constBegin(); it != loaded.constEnd(); ++it) {
        dataBus_->clearChannelData(it.key());
        dataBus_->publishBatch(it.key(), it.value());
        charts_[0]->bindChannel(it.key(), true);
    }
    onRenderTick();
}

void ChartModule::onClearPlot() {
    dataBus_->clearAllData();
    for (auto *w : charts_) {
        if (w) w->updateData(0.0, true, false, 0.0, false);
    }
}

void ChartModule::onExportPng() {
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Export Chart 1 Image"), QStringLiteral("chart.png"),
        QStringLiteral("PNG Image (*.png)"));
    if (!path.isEmpty()) {
        charts_[0]->savePng(path);
    }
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
