#include "views/ChartView.h"

#include "qcustomplot.h"

#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QTextStream>
#include <QVBoxLayout>
#include <cmath>

namespace emb {

ChartModule::ChartModule(DataBus *dataBus, QWidget *parent)
    : QObject(parent), dataBus_(dataBus) {
    // ---- Side Bar: Live DataBus Channel Explorer ----
    sideBar_ = new QWidget(parent);
    auto *sbLayout = new QVBoxLayout(sideBar_);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(8);

    auto *sbTitle = new QLabel(QStringLiteral("DATABUS CHANNELS"), sideBar_);
    sbTitle->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 600; color: #9e9e9e;"));
    sbLayout->addWidget(sbTitle);

    channelList_ = new QListWidget(sideBar_);
    sbLayout->addWidget(channelList_, 1);

    auto *ctrlLabel = new QLabel(QStringLiteral("PLOT CONTROLS"), sideBar_);
    ctrlLabel->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 600; color: #9e9e9e;"));
    sbLayout->addWidget(ctrlLabel);

    windowCombo_ = new QComboBox(sideBar_);
    windowCombo_->addItem(QStringLiteral("Window: 5 sec"), 5.0);
    windowCombo_->addItem(QStringLiteral("Window: 10 sec"), 10.0);
    windowCombo_->addItem(QStringLiteral("Window: 30 sec"), 30.0);
    windowCombo_->addItem(QStringLiteral("Window: 60 sec"), 60.0);
    windowCombo_->addItem(QStringLiteral("Window: All Buffered"), 0.0);
    windowCombo_->setCurrentIndex(1);
    sbLayout->addWidget(windowCombo_);

    autoScaleYCheck_ = new QCheckBox(QStringLiteral("Auto-scale Y Axis"), sideBar_);
    autoScaleYCheck_->setChecked(true);
    sbLayout->addWidget(autoScaleYCheck_);

    pauseBtn_ = new QPushButton(QStringLiteral("Pause"), sideBar_);
    pauseBtn_->setCheckable(true);
    pauseBtn_->setProperty("secondary", true);
    sbLayout->addWidget(pauseBtn_);

    auto *clearBtn = new QPushButton(QStringLiteral("Clear Buffers"), sideBar_);
    clearBtn->setProperty("secondary", true);
    sbLayout->addWidget(clearBtn);

    auto *exportRow = new QHBoxLayout();
    auto *pngBtn = new QPushButton(QStringLiteral("Save PNG"), sideBar_);
    pngBtn->setProperty("secondary", true);
    auto *csvBtn = new QPushButton(QStringLiteral("Export CSV"), sideBar_);
    csvBtn->setProperty("secondary", true);
    exportRow->addWidget(pngBtn);
    exportRow->addWidget(csvBtn);
    sbLayout->addLayout(exportRow);

    // ---- Main Workspace: Real-Time QCustomPlot ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(6);

    auto *topInfo = new QHBoxLayout();
    auto *titleLbl = new QLabel(QStringLiteral("Universal Multi-Interface Plotter (60 FPS Decimated)"), mainView_);
    titleLbl->setStyleSheet(QStringLiteral("font-weight: 600;"));
    cursorReadout_ = new QLabel(QStringLiteral("Cursor: —"), mainView_);
    cursorReadout_->setStyleSheet(QStringLiteral("color: #9e9e9e;"));
    topInfo->addWidget(titleLbl);
    topInfo->addStretch();
    topInfo->addWidget(cursorReadout_);
    mainLayout->addLayout(topInfo);

    plot_ = new QCustomPlot(mainView_);
    plot_->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);
    plot_->legend->setVisible(true);
    plot_->xAxis->setLabel(QStringLiteral("Time (s)"));
    plot_->yAxis->setLabel(QStringLiteral("Amplitude"));
    mainLayout->addWidget(plot_, 1);

    setupPlotStyling(true);

    // Mouse cursor coordinate readout
    connect(plot_, &QCustomPlot::mouseMove, this, [this](QMouseEvent *ev) {
        const double x = plot_->xAxis->pixelToCoord(ev->position().x());
        const double y = plot_->yAxis->pixelToCoord(ev->position().y());
        cursorReadout_->setText(QStringLiteral("t = %1 s   |   y = %2")
                                    .arg(x, 0, 'f', 3)
                                    .arg(y, 0, 'f', 4));
    });

    connect(clearBtn, &QPushButton::clicked, this, &ChartModule::onClearPlot);
    connect(pngBtn, &QPushButton::clicked, this, &ChartModule::onExportPng);
    connect(csvBtn, &QPushButton::clicked, this, &ChartModule::onExportCsv);
    connect(pauseBtn_, &QPushButton::toggled, this, [this](bool paused) {
        pauseBtn_->setText(paused ? QStringLiteral("Resume") : QStringLiteral("Pause"));
    });

    connect(dataBus_, &DataBus::channelAdded, this, &ChartModule::onChannelAdded);
    connect(dataBus_, &DataBus::channelsCleared, this, &ChartModule::onChannelsCleared);

    for (const QString &uri : dataBus_->channelUris()) {
        onChannelAdded(uri);
    }

    renderTimer_ = new QTimer(this);
    renderTimer_->setInterval(33); // ~30 FPS UI update tick (zero CPU waste on byte bursts)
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
        QColor(QStringLiteral("#4fc1ff")), // cyan blue
        QColor(QStringLiteral("#4ec9b0")), // teal green
        QColor(QStringLiteral("#ce9178")), // warm orange
        QColor(QStringLiteral("#c586c0")), // purple
        QColor(QStringLiteral("#dcdcaa")), // soft yellow
        QColor(QStringLiteral("#f44747")), // red
        QColor(QStringLiteral("#9cdcfe")), // light blue
        QColor(QStringLiteral("#b5cea8"))  // sage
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

void ChartModule::onChannelAdded(const QString &uri) {
    if (graphs_.contains(uri)) return;

    const QColor col = colorForIndex(colorCounter_++);
    QCPGraph *graph = plot_->addGraph();
    graph->setName(uri);
    graph->setPen(QPen(col, 1.8));
    graphs_.insert(uri, graph);

    auto *item = new QListWidgetItem(uri, channelList_);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    item->setForeground(QBrush(col));
    item->setData(Qt::UserRole, uri);
    channelItems_.insert(uri, item);
}

void ChartModule::onChannelsCleared() {
    plot_->clearGraphs();
    graphs_.clear();
    channelList_->clear();
    channelItems_.clear();
    colorCounter_ = 0;
    plot_->replot(QCustomPlot::rpQueuedReplot);
}

void ChartModule::onRenderTick() {
    if (pauseBtn_->isChecked() || graphs_.isEmpty()) return;

    const double windowSec = windowCombo_->currentData().toDouble();
    double latestX = -1.0;
    double earliestX = 1e30;
    double minY = 1e30;
    double maxY = -1e30;
    bool hasAnyPoint = false;

    for (auto it = graphs_.constBegin(); it != graphs_.constEnd(); ++it) {
        const QString &uri = it.key();
        QCPGraph *graph = it.value();
        QListWidgetItem *item = channelItems_.value(uri);

        const bool visible = item && item->checkState() == Qt::Checked;
        graph->setVisible(visible);

        const auto st = dataBus_->channelStats(uri);
        if (item) {
            item->setText(QStringLiteral("%1\n  %2  (%3 Hz)")
                              .arg(uri)
                              .arg(st.latestValue, 0, 'f', 3)
                              .arg(st.sampleRateHz, 0, 'f', 0));
        }

        if (!visible) continue;

        const auto pts = dataBus_->snapshot(uri, 2500, windowSec);
        if (pts.empty()) continue;

        QVector<double> xs;
        QVector<double> ys;
        xs.reserve(static_cast<qsizetype>(pts.size()));
        ys.reserve(static_cast<qsizetype>(pts.size()));
        for (const auto &p : pts) {
            xs.push_back(p.timestampSec);
            ys.push_back(p.value);
            if (p.timestampSec > latestX) latestX = p.timestampSec;
            if (p.timestampSec < earliestX) earliestX = p.timestampSec;
            if (p.value < minY) minY = p.value;
            if (p.value > maxY) maxY = p.value;
        }
        graph->setData(xs, ys, true);
        hasAnyPoint = true;
    }

    if (hasAnyPoint) {
        if (windowSec > 0.0) {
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
    for (auto *g : graphs_) {
        g->data()->clear();
    }
    plot_->replot(QCustomPlot::rpQueuedReplot);
}

void ChartModule::onExportPng() {
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Export Chart Image"), QStringLiteral("chart.png"),
        QStringLiteral("PNG Image (*.png)"));
    if (!path.isEmpty()) {
        plot_->savePng(path, 1600, 900);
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
