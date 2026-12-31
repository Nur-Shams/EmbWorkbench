#include "widgets/SmartChartWidget.h"

#include "dsp/FftEngine.h"

#include <QColorDialog>
#include <QFrame>
#include <QGraphicsLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtCharts/QLegendMarker>
#include <algorithm>
#include <cmath>

namespace emb {

SmartChartWidget::SmartChartWidget(int chartIndex, DataBus *dataBus, QWidget *parent)
    : QWidget(parent), chartIndex_(chartIndex), dataBus_(dataBus) {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(2, 2, 2, 2);
    root->setSpacing(2);

    // ---- Top Compact Chart HUD Bar ----
    auto *hudFrame = new QFrame(this);
    hudFrame->setStyleSheet(QStringLiteral(
        "QFrame { background-color: #25282e; border: 1px solid #353942; border-radius: 2px; }"));
    auto *hud = new QHBoxLayout(hudFrame);
    hud->setContentsMargins(6, 2, 6, 2);
    hud->setSpacing(5);

    auto *titleLbl = new QLabel(QStringLiteral("Chart %1").arg(chartIndex_ + 1), hudFrame);
    titleLbl->setStyleSheet(QStringLiteral("font-weight: 700; color: #41cd52; border: none; font-size: 8.5pt;"));
    hud->addWidget(titleLbl);

    sourcesBtn_ = new QToolButton(hudFrame);
    sourcesBtn_->setText(QStringLiteral("Sources ▾"));
    sourcesBtn_->setPopupMode(QToolButton::InstantPopup);
    sourcesBtn_->setToolTip(QStringLiteral("Select channels/sources and line colors for this chart"));
    sourcesBtn_->setStyleSheet(QStringLiteral(
        "QToolButton { background: #343840; color: #dce0e6; border: 1px solid #464b55; border-radius: 2px; padding: 1px 6px; font-size: 8pt; }"
        "QToolButton:hover { background: #404550; }"));
    sourcesMenu_ = new QMenu(sourcesBtn_);
    sourcesBtn_->setMenu(sourcesMenu_);
    hud->addWidget(sourcesBtn_);

    auto *colorBtn = new QToolButton(hudFrame);
    colorBtn->setText(QStringLiteral("Color"));
    colorBtn->setToolTip(QStringLiteral("Change line color for active series"));
    colorBtn->setStyleSheet(sourcesBtn_->styleSheet());
    hud->addWidget(colorBtn);

    procCombo_ = new QComboBox(hudFrame);
    procCombo_->setMaximumWidth(115);
    procCombo_->addItems({
        QStringLiteral("Raw"),
        QStringLiteral("MovAvg (8)"),
        QStringLiteral("EMA (0.15)"),
        QStringLiteral("DC Remove"),
        QStringLiteral("dy/dt"),
        QStringLiteral("|x| Envelope"),
        QStringLiteral("Quick FFT")
    });
    hud->addWidget(procCombo_);

    legendBtn_ = new QToolButton(hudFrame);
    legendBtn_->setText(QStringLiteral("Legend"));
    legendBtn_->setCheckable(true);
    legendBtn_->setChecked(true);
    legendBtn_->setStyleSheet(QStringLiteral(
        "QToolButton { background: #343840; color: #dce0e6; border: 1px solid #464b55; border-radius: 2px; padding: 1px 5px; font-size: 8pt; }"
        "QToolButton:checked { background: #2d7cc4; color: white; border-color: #2d7cc4; }"));
    hud->addWidget(legendBtn_);

    threshBtn_ = new QToolButton(hudFrame);
    threshBtn_->setText(QStringLiteral("TH"));
    threshBtn_->setCheckable(true);
    threshBtn_->setToolTip(QStringLiteral("Show threshold line & breach detector"));
    threshBtn_->setStyleSheet(legendBtn_->styleSheet());
    hud->addWidget(threshBtn_);

    threshSpin_ = new QDoubleSpinBox(hudFrame);
    threshSpin_->setRange(-1e6, 1e6);
    threshSpin_->setDecimals(2);
    threshSpin_->setValue(0.8);
    threshSpin_->setMaximumWidth(68);
    hud->addWidget(threshSpin_);

    peakBtn_ = new QToolButton(hudFrame);
    peakBtn_->setText(QStringLiteral("Peaks"));
    peakBtn_->setCheckable(true);
    peakBtn_->setToolTip(QStringLiteral("Detect and mark local signal peaks"));
    peakBtn_->setStyleSheet(legendBtn_->styleSheet());
    hud->addWidget(peakBtn_);

    auto *resetBtn = new QToolButton(hudFrame);
    resetBtn->setText(QStringLiteral("Reset"));
    resetBtn->setToolTip(QStringLiteral("Reset zoom & auto-range (or right-click chart)"));
    resetBtn->setStyleSheet(sourcesBtn_->styleSheet());
    hud->addWidget(resetBtn);

    breachBadge_ = new QLabel(hudFrame);
    breachBadge_->setStyleSheet(QStringLiteral(
        "background: #b23228; color: white; border-radius: 2px; padding: 1px 5px; font-size: 8pt; font-weight: 700;"));
    breachBadge_->setVisible(false);
    hud->addWidget(breachBadge_);
    hud->addStretch();

    root->addWidget(hudFrame);

    // ---- Qt Charts QChart & QChartView ----
    chart_ = new QChart();
    chart_->setMargins(QMargins(4, 4, 4, 4));
    chart_->layout()->setContentsMargins(0, 0, 0, 0);
    chart_->setBackgroundRoundness(0);
    chart_->setAnimationOptions(QChart::NoAnimation);
    chart_->legend()->setAlignment(Qt::AlignTop);
    chart_->legend()->setVisible(true);

    axisX_ = new QValueAxis(chart_);
    axisY_ = new QValueAxis(chart_);
    axisX_->setTickCount(6);
    axisY_->setTickCount(5);
    axisX_->setTitleText(QStringLiteral("Time (s)"));
    axisY_->setTitleText(QStringLiteral("Amplitude"));
    chart_->addAxis(axisX_, Qt::AlignBottom);
    chart_->addAxis(axisY_, Qt::AlignLeft);

    thresholdSeries_ = new QLineSeries(chart_);
    thresholdSeries_->setName(QStringLiteral("Threshold"));
    thresholdSeries_->setPen(QPen(QColor(0xf4, 0x47, 0x47), 1.4, Qt::DashLine));
    thresholdSeries_->setVisible(false);
    chart_->addSeries(thresholdSeries_);
    thresholdSeries_->attachAxis(axisX_);
    thresholdSeries_->attachAxis(axisY_);

    peakSeries_ = new QScatterSeries(chart_);
    peakSeries_->setName(QStringLiteral("Peaks"));
    peakSeries_->setMarkerShape(QScatterSeries::MarkerShapeCircle);
    peakSeries_->setMarkerSize(7.5);
    peakSeries_->setColor(QColor(0xf5, 0xc2, 0x42));
    peakSeries_->setBorderColor(QColor(0x1e, 0x1e, 0x1e));
    peakSeries_->setVisible(false);
    chart_->addSeries(peakSeries_);
    peakSeries_->attachAxis(axisX_);
    peakSeries_->attachAxis(axisY_);

    chartView_ = new QChartView(chart_, this);
    chartView_->setRenderHint(QPainter::Antialiasing, true);
    chartView_->setRubberBand(QChartView::RectangleRubberBand);
    chartView_->viewport()->installEventFilter(this);
    root->addWidget(chartView_, 1);

    // ---- Bottom Dynamic Signal Stats HUD ----
    statsHudLabel_ = new QLabel(QStringLiteral("No signal selected"), this);
    statsHudLabel_->setStyleSheet(QStringLiteral(
        "background: #1b1d22; color: #9ea4b0; padding: 2px 6px; font-size: 8pt; font-family: monospace;"));
    root->addWidget(statsHudLabel_);

    connect(legendBtn_, &QToolButton::toggled, this, [this](bool on) {
        chart_->legend()->setVisible(on);
    });
    connect(resetBtn, &QToolButton::clicked, this, &SmartChartWidget::onResetZoom);
    connect(colorBtn, &QToolButton::clicked, this, &SmartChartWidget::onOpenColorPicker);

    applyTheme(true);
    refreshChannelMenu();
}

QColor SmartChartWidget::defaultColorFor(int idx) {
    static const QList<QColor> kPalette = {
        QColor(QStringLiteral("#4fc1ff")),
        QColor(QStringLiteral("#41cd52")),
        QColor(QStringLiteral("#f5a623")),
        QColor(QStringLiteral("#c586c0")),
        QColor(QStringLiteral("#4ec9b0")),
        QColor(QStringLiteral("#f44747")),
        QColor(QStringLiteral("#dcdcaa")),
        QColor(QStringLiteral("#9cdcfe"))
    };
    return kPalette.at(idx % kPalette.size());
}

void SmartChartWidget::applyTheme(bool isDark) {
    isDark_ = isDark;
    const QColor bg = isDark ? QColor(0x1b, 0x1d, 0x21) : QColor(0xff, 0xff, 0xff);
    const QColor plotBg = isDark ? QColor(0x16, 0x18, 0x1c) : QColor(0xfa, 0xfb, 0xfc);
    const QColor fg = isDark ? QColor(0xd2, 0xd6, 0xdc) : QColor(0x25, 0x28, 0x2e);
    const QColor grid = isDark ? QColor(0x2c, 0x30, 0x38) : QColor(0xde, 0xe2, 0xe8);

    chart_->setBackgroundBrush(QBrush(bg));
    chart_->setPlotAreaBackgroundBrush(QBrush(plotBg));
    chart_->setPlotAreaBackgroundVisible(true);
    chart_->legend()->setLabelColor(fg);
    chartView_->setBackgroundBrush(QBrush(bg));

    for (QValueAxis *ax : {axisX_, axisY_}) {
        ax->setLinePenColor(grid);
        ax->setGridLineColor(grid);
        ax->setLabelsColor(fg);
        ax->setTitleBrush(QBrush(fg));
        QFont f = ax->labelsFont();
        f.setPointSize(8);
        ax->setLabelsFont(f);
        ax->setTitleFont(f);
    }
}

void SmartChartWidget::applyRenderSettings(bool antialiasing, bool openGl) {
    chartView_->setRenderHint(QPainter::Antialiasing, antialiasing);
    useOpenGl_ = openGl;
    for (auto *s : seriesMap_) {
        s->setUseOpenGL(openGl);
    }
}

void SmartChartWidget::bindChannel(const QString &uri, bool enabled) {
    if (enabled) {
        selectedChannels_.insert(uri);
        if (!seriesMap_.contains(uri)) {
            auto *s = new QLineSeries(chart_);
            s->setName(uri);
            const QColor col = colorMap_.contains(uri) ? colorMap_.value(uri) : defaultColorFor(colorCounter_++);
            colorMap_.insert(uri, col);
            s->setPen(QPen(col, 1.6));
            s->setUseOpenGL(useOpenGl_);
            chart_->addSeries(s);
            s->attachAxis(axisX_);
            s->attachAxis(axisY_);
            seriesMap_.insert(uri, s);
        }
        seriesMap_.value(uri)->setVisible(true);
    } else {
        selectedChannels_.remove(uri);
        if (seriesMap_.contains(uri)) {
            seriesMap_.value(uri)->setVisible(false);
        }
    }
    refreshChannelMenu();
}

void SmartChartWidget::clearAssignedChannels() {
    for (auto *s : seriesMap_) {
        chart_->removeSeries(s);
        delete s;
    }
    seriesMap_.clear();
    selectedChannels_.clear();
    thresholdSeries_->clear();
    peakSeries_->clear();
    colorCounter_ = 0;
    refreshChannelMenu();
}

void SmartChartWidget::refreshChannelMenu() {
    sourcesMenu_->clear();
    const QStringList uris = dataBus_->channelUris();
    if (uris.isEmpty()) {
        auto *emptyAct = sourcesMenu_->addAction(QStringLiteral("(No active channels)"));
        emptyAct->setEnabled(false);
        return;
    }

    for (const QString &uri : uris) {
        if (autoAcceptChannels_ && !seriesMap_.contains(uri)) {
            bindChannel(uri, true);
            return; // bindChannel calls refreshChannelMenu
        }
        auto *act = sourcesMenu_->addAction(uri);
        act->setCheckable(true);
        act->setChecked(selectedChannels_.contains(uri));
        connect(act, &QAction::toggled, this, [this, uri](bool on) {
            autoAcceptChannels_ = false;
            bindChannel(uri, on);
        });
    }
}

void SmartChartWidget::onOpenColorPicker() {
    if (selectedChannels_.isEmpty()) return;
    const QString targetUri = *selectedChannels_.begin();
    const QColor init = colorMap_.value(targetUri, QColor(0x4f, 0xc1, 0xff));
    const QColor picked = QColorDialog::getColor(init, this, QStringLiteral("Pick Line Color (%1)").arg(targetUri));
    if (picked.isValid()) {
        colorMap_.insert(targetUri, picked);
        rebuildSeriesStyle(targetUri);
    }
}

void SmartChartWidget::rebuildSeriesStyle(const QString &uri) {
    if (auto *s = seriesMap_.value(uri)) {
        s->setPen(QPen(colorMap_.value(uri, Qt::cyan), 1.6));
    }
}

void SmartChartWidget::onResetZoom() {
    userZoomed_ = false;
    chart_->zoomReset();
}

bool SmartChartWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == chartView_->viewport()) {
        if (event->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(event);
            userZoomed_ = true;
            if (we->angleDelta().y() > 0) chart_->zoom(1.15);
            else chart_->zoom(0.87);
            return true;
        }
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::RightButton) {
                onResetZoom();
                return true;
            }
            if (me->button() == Qt::LeftButton) {
                userZoomed_ = true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

std::vector<SamplePoint> SmartChartWidget::applyDynamicProcessing(const std::vector<SamplePoint> &pts) const {
    const auto mode = static_cast<DynamicProcMode>(procCombo_->currentIndex());
    if (mode == DynamicProcMode::Raw || pts.size() < 4) return pts;

    std::vector<SamplePoint> out;
    out.reserve(pts.size());

    if (mode == DynamicProcMode::MovingAverage) {
        constexpr std::size_t W = 8;
        double sum = 0.0;
        for (std::size_t i = 0; i < pts.size(); ++i) {
            sum += pts[i].value;
            if (i >= W) sum -= pts[i - W].value;
            const double denom = static_cast<double>(std::min(i + 1, W));
            out.push_back({pts[i].timestampSec, sum / denom});
        }
        return out;
    }
    if (mode == DynamicProcMode::EmaLowpass) {
        constexpr double alpha = 0.15;
        double acc = pts[0].value;
        for (const auto &p : pts) {
            acc += alpha * (p.value - acc);
            out.push_back({p.timestampSec, acc});
        }
        return out;
    }
    if (mode == DynamicProcMode::DcRemove) {
        double mean = 0.0;
        for (const auto &p : pts) mean += p.value;
        mean /= static_cast<double>(pts.size());
        for (const auto &p : pts) out.push_back({p.timestampSec, p.value - mean});
        return out;
    }
    if (mode == DynamicProcMode::Derivative) {
        out.push_back({pts[0].timestampSec, 0.0});
        for (std::size_t i = 1; i < pts.size(); ++i) {
            const double dt = std::max(1e-6, pts[i].timestampSec - pts[i - 1].timestampSec);
            out.push_back({pts[i].timestampSec, (pts[i].value - pts[i - 1].value) / dt});
        }
        return out;
    }
    if (mode == DynamicProcMode::EnvelopeAbs) {
        for (const auto &p : pts) out.push_back({p.timestampSec, std::abs(p.value)});
        return out;
    }
    if (mode == DynamicProcMode::QuickFft) {
        const double totalDt = pts.back().timestampSec - pts.front().timestampSec;
        const double fs = (totalDt > 1e-6) ? (static_cast<double>(pts.size() - 1) / totalDt) : 200.0;
        std::vector<double> vals;
        vals.reserve(pts.size());
        for (const auto &p : pts) vals.push_back(p.value);
        const auto spec = dsp::FftEngine::computeSpectrum(vals, fs, dsp::FftWindow::Hann);
        for (std::size_t k = 0; k < spec.freqHz.size(); ++k) {
            out.push_back({spec.freqHz[k], spec.magDb[k]});
        }
        return out;
    }
    return pts;
}

void SmartChartWidget::updateData(double windowSeconds,
                                  bool autoScaleY,
                                  bool triggeredMode,
                                  double triggerTime,
                                  bool triggerFound) {
    if (!isVisible()) return;

    const auto procMode = static_cast<DynamicProcMode>(procCombo_->currentIndex());
    const bool isFft = (procMode == DynamicProcMode::QuickFft);
    axisX_->setTitleText(isFft ? QStringLiteral("Frequency (Hz)")
                               : (triggeredMode ? QStringLiteral("Trigger Offset (s)") : QStringLiteral("Time (s)")));
    axisY_->setTitleText(isFft ? QStringLiteral("Magnitude (dBFS)") : QStringLiteral("Amplitude"));

    const std::size_t maxSnapPts = static_cast<std::size_t>(qBound(250, chartView_->width() * 2, 1400));

    double minX = 1e30, maxX = -1e30;
    double minY = 1e30, maxY = -1e30;
    bool hasAny = false;

    int breachCount = 0;
    const bool showThresh = threshBtn_->isChecked();
    const double thVal = threshSpin_->value();
    const bool showPeaks = peakBtn_->isChecked();
    QList<QPointF> peakPoints;

    double statSum = 0.0, statSq = 0.0;
    double statMin = 1e30, statMax = -1e30;
    std::size_t statCount = 0;
    bool statsCaptured = false;

    for (auto it = seriesMap_.constBegin(); it != seriesMap_.constEnd(); ++it) {
        const QString &uri = it.key();
        QLineSeries *series = it.value();
        if (!selectedChannels_.contains(uri)) {
            series->setVisible(false);
            for (auto *m : chart_->legend()->markers(series)) m->setVisible(false);
            continue;
        }
        series->setVisible(true);
        for (auto *m : chart_->legend()->markers(series)) m->setVisible(true);

        const auto rawPts = dataBus_->snapshot(uri, maxSnapPts, windowSeconds);
        if (rawPts.empty()) continue;

        const auto procPts = applyDynamicProcessing(rawPts);
        if (procPts.empty()) continue;

        const bool collectStatsForThis = !statsCaptured;
        QList<QPointF> qpts;
        qpts.reserve(static_cast<qsizetype>(procPts.size()));
        for (std::size_t i = 0; i < procPts.size(); ++i) {
            const double xv = (!isFft && triggeredMode && triggerFound)
                                  ? (procPts[i].timestampSec - triggerTime)
                                  : procPts[i].timestampSec;
            const double yv = procPts[i].value;
            qpts.append(QPointF(xv, yv));

            if (xv < minX) minX = xv;
            if (xv > maxX) maxX = xv;
            if (yv < minY) minY = yv;
            if (yv > maxY) maxY = yv;

            if (showThresh && yv >= thVal) ++breachCount;

            if (collectStatsForThis) {
                statSum += yv;
                statSq += yv * yv;
                if (yv < statMin) statMin = yv;
                if (yv > statMax) statMax = yv;
                ++statCount;
            }
        }
        if (collectStatsForThis && statCount > 0) {
            statsCaptured = true;
        }

        // Peak detection on primary series
        if (showPeaks && procPts.size() >= 5 && peakPoints.size() < 40) {
            const double span = std::max(1e-6, maxY - minY);
            const double minPeakHeight = minY + 0.65 * span;
            for (std::size_t i = 2; i + 2 < qpts.size(); ++i) {
                const double y = qpts[static_cast<qsizetype>(i)].y();
                if (y >= minPeakHeight &&
                    y > qpts[static_cast<qsizetype>(i - 1)].y() &&
                    y >= qpts[static_cast<qsizetype>(i + 1)].y() &&
                    y > qpts[static_cast<qsizetype>(i - 2)].y() &&
                    y >= qpts[static_cast<qsizetype>(i + 2)].y()) {
                    peakPoints.append(qpts[static_cast<qsizetype>(i)]);
                    if (peakPoints.size() >= 40) break;
                }
            }
        }

        series->replace(qpts);
        hasAny = true;
    }

    for (auto *m : chart_->legend()->markers(thresholdSeries_)) m->setVisible(showThresh);
    for (auto *m : chart_->legend()->markers(peakSeries_)) m->setVisible(showPeaks);

    if (hasAny && !userZoomed_) {
        if (isFft) {
            axisX_->setRange(minX, std::max(minX + 1.0, maxX));
        } else if (triggeredMode && triggerFound) {
            const double span = (windowSeconds > 0.0) ? std::min(windowSeconds, 2.0) : 1.0;
            axisX_->setRange(-span * 0.5, span * 0.5);
        } else if (windowSeconds > 0.0) {
            axisX_->setRange(std::max(0.0, maxX - windowSeconds), std::max(windowSeconds, maxX));
        } else {
            axisX_->setRange(minX, std::max(minX + 0.1, maxX));
        }

        if (autoScaleY && maxY >= minY) {
            double yLo = minY;
            double yHi = maxY;
            if (showThresh) {
                yLo = std::min(yLo, thVal);
                yHi = std::max(yHi, thVal);
            }
            const double pad = std::max(0.1, (yHi - yLo) * 0.12);
            axisY_->setRange(yLo - pad, yHi + pad);
        }
    }

    // Threshold line & breach HUD badge
    thresholdSeries_->setVisible(showThresh && hasAny);
    if (showThresh && hasAny) {
        thresholdSeries_->replace({QPointF(axisX_->min(), thVal), QPointF(axisX_->max(), thVal)});
        breachBadge_->setVisible(breachCount > 0);
        if (breachCount > 0) {
            breachBadge_->setText(QStringLiteral("TH BREACH (%1)").arg(breachCount));
        }
    } else {
        breachBadge_->setVisible(false);
    }

    // Peak markers
    peakSeries_->setVisible(showPeaks && !peakPoints.isEmpty());
    if (showPeaks) {
        peakSeries_->replace(peakPoints);
    }

    // Dynamic Stats HUD
    if (statCount > 0) {
        const double mean = statSum / static_cast<double>(statCount);
        const double rms = std::sqrt(statSq / static_cast<double>(statCount));
        const double vpp = statMax - statMin;
        statsHudLabel_->setText(
            QStringLiteral("Max: %1  |  Min: %2  |  Vpp: %3  |  RMS: %4  |  Mean: %5  |  Peaks: %6")
                .arg(statMax, 0, 'f', 3)
                .arg(statMin, 0, 'f', 3)
                .arg(vpp, 0, 'f', 3)
                .arg(rms, 0, 'f', 3)
                .arg(mean, 0, 'f', 3)
                .arg(peakPoints.size()));
    }
}

bool SmartChartWidget::savePng(const QString &filePath) {
    return chartView_->grab().save(filePath, "PNG");
}

} // namespace emb
