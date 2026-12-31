#include "dashboard/DashboardView.h"

#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QSvgRenderer>
#include <QVBoxLayout>
#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <algorithm>
#include <cmath>

Q_DECLARE_METATYPE(emb::DashboardItemSpec)

namespace emb {

using ScalarMap = QHash<QString, double>;
using SeriesMap = QHash<QString, QList<QPointF>>;

namespace {
QIcon makeDashIcon(const QString &svgBody, const QString &colorHex) {
    const QString full = QStringLiteral(
                             "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' "
                             "fill='none' stroke='%1' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>%2</svg>")
                             .arg(colorHex, svgBody);
    QSvgRenderer r(full.toUtf8());
    QPixmap px(18, 18);
    px.fill(Qt::transparent);
    QPainter p(&px);
    r.render(&p);
    return QIcon(px);
}

QToolButton *makeDashBtn(QWidget *parent, const QString &svgBody, const QString &colorHex, const QString &tip) {
    auto *btn = new QToolButton(parent);
    btn->setIcon(makeDashIcon(svgBody, colorHex));
    btn->setIconSize(QSize(16, 16));
    btn->setFixedSize(26, 24);
    btn->setToolTip(tip);
    return btn;
}

int snapCoord(int val, bool snap, int gridSize) {
    if (!snap || gridSize <= 1) return std::max(0, val);
    return std::max(0, ((val + gridSize / 2) / gridSize) * gridSize);
}
} // namespace

// ============================================================================
// DesignerCanvasWidget — Qt UI Designer-style Grid Canvas
// ============================================================================
class DesignerCanvasWidget : public QWidget {
public:
    explicit DesignerCanvasWidget(QWidget *parent = nullptr) : QWidget(parent) {}

    void setGridConfig(bool showGrid, int gridSize) {
        showGrid_ = showGrid;
        gridSize_ = std::clamp(gridSize, 4, 60);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(0x1a, 0x1c, 0x20));
        if (!showGrid_) return;

        const int g = gridSize_;
        const int major = g * 5;

        // Major guide lines
        p.setPen(QPen(QColor(0x27, 0x2b, 0x33), 1));
        for (int x = 0; x < width(); x += major) p.drawLine(x, 0, x, height());
        for (int y = 0; y < height(); y += major) p.drawLine(0, y, width(), y);

        // Minor Qt Designer grid dots
        p.setPen(QColor(0x3a, 0x40, 0x4c));
        for (int y = 0; y < height(); y += g) {
            for (int x = 0; x < width(); x += g) {
                p.drawPoint(x, y);
            }
        }
    }

private:
    bool showGrid_ = true;
    int gridSize_ = 10;
};

// ============================================================================
// Custom-painted Radial Gauge
// ============================================================================
class RadialGaugeWidget : public QWidget {
public:
    explicit RadialGaugeWidget(QWidget *parent = nullptr) : QWidget(parent) {}
    void setRange(double lo, double hi) { min_ = lo; max_ = (hi > lo) ? hi : lo + 1.0; update(); }
    void setUnits(const QString &u) { units_ = u; update(); }
    void setValue(double v) { val_ = v; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const double side = std::min(width(), height()) - 14.0;
        if (side < 36) return;
        const QRectF arcRect((width() - side) * 0.5, (height() - side) * 0.5 + 4, side, side);

        p.setPen(QPen(QColor(0x3a, 0x3e, 0x46), 9, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, -30 * 16, 240 * 16);

        const double norm = qBound(0.0, (val_ - min_) / (max_ - min_), 1.0);
        const QColor valCol = (norm > 0.85) ? QColor(0xf4, 0x47, 0x47)
                                            : (norm > 0.65 ? QColor(0xdc, 0xdc, 0xaa) : QColor(0x4e, 0xc9, 0xb0));
        p.setPen(QPen(valCol, 9, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, 210 * 16, -static_cast<int>(norm * 240.0 * 16.0));

        p.setPen(QColor(0xff, 0xff, 0xff));
        QFont f = font();
        f.setBold(true);
        f.setPointSize(13);
        p.setFont(f);
        p.drawText(rect().adjusted(0, 6, 0, -10), Qt::AlignCenter, QString::number(val_, 'f', 2));

        f.setBold(false);
        f.setPointSize(8);
        p.setFont(f);
        p.setPen(QColor(0x9e, 0xa4, 0xb0));
        p.drawText(rect().adjusted(0, 0, 0, -4), Qt::AlignBottom | Qt::AlignHCenter, units_);
    }

private:
    double min_ = -2.0, max_ = 2.0, val_ = 0.0;
    QString units_;
};

// ============================================================================
// Custom-painted Glowing LED
// ============================================================================
class LedIndicatorWidget : public QWidget {
public:
    explicit LedIndicatorWidget(QWidget *parent = nullptr) : QWidget(parent) {}
    void setState(bool on, const QString &label) { on_ = on; label_ = label; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QPointF c(width() * 0.5, height() * 0.43);
        const double r = std::max(8.0, std::min(width(), height()) * 0.23);

        QRadialGradient grad(c, r * 1.4);
        if (on_) {
            grad.setColorAt(0.0, QColor(0x9c, 0xff, 0xd8));
            grad.setColorAt(0.55, QColor(0x4e, 0xc9, 0xb0));
            grad.setColorAt(1.0, QColor(0x1f, 0x7a, 0x64, 40));
        } else {
            grad.setColorAt(0.0, QColor(0x55, 0x55, 0x55));
            grad.setColorAt(0.8, QColor(0x2d, 0x2d, 0x30));
            grad.setColorAt(1.0, QColor(0x1e, 0x1e, 0x1e));
        }
        p.setBrush(grad);
        p.setPen(QPen(on_ ? QColor(0x4e, 0xc9, 0xb0) : QColor(0x55, 0x55, 0x55), 1.8));
        p.drawEllipse(c, r, r);

        p.setPen(QColor(0xd4, 0xd8, 0xe0));
        p.drawText(rect().adjusted(4, 0, -4, -4), Qt::AlignBottom | Qt::AlignHCenter, label_);
    }

private:
    bool on_ = false;
    QString label_;
};

// ============================================================================
// DashboardTileWidget — Draggable, Resizable, Qt Charts MiniPlot, Bindable
// ============================================================================
class DashboardTileWidget : public QFrame {
    Q_OBJECT

public:
    DashboardTileWidget(const DashboardItemSpec &spec,
                        DataBus *bus,
                        TransportManager *transportMgr,
                        AppSettings *settings,
                        QWidget *parent)
        : QFrame(parent), spec_(spec), dataBus_(bus), transportMgr_(transportMgr), settings_(settings) {
        setGeometry(spec_.x, spec_.y, spec_.w, spec_.h);
        setMouseTracking(true);
        setFrameShape(QFrame::StyledPanel);

        auto *vbox = new QVBoxLayout(this);
        vbox->setContentsMargins(8, 6, 8, 6);
        vbox->setSpacing(3);

        auto *hdrRow = new QHBoxLayout();
        hdrRow->setContentsMargins(0, 0, 0, 0);
        titleLabel_ = new QLabel(spec_.title, this);
        titleLabel_->setStyleSheet(QStringLiteral("font-weight: 600; font-size: 9pt; color: #d0d4dc; background: transparent;"));
        bindingBadge_ = new QLabel(this);
        bindingBadge_->setStyleSheet(QStringLiteral("font-size: 7.5pt; color: #7f8794; background: transparent;"));
        hdrRow->addWidget(titleLabel_, 1);
        hdrRow->addWidget(bindingBadge_);
        vbox->addLayout(hdrRow);

        if (spec_.kind == QStringLiteral("Gauge")) {
            gauge_ = new RadialGaugeWidget(this);
            gauge_->setRange(spec_.minVal, spec_.maxVal);
            gauge_->setUnits(spec_.units);
            vbox->addWidget(gauge_, 1);
        } else if (spec_.kind == QStringLiteral("Led")) {
            led_ = new LedIndicatorWidget(this);
            led_->setState(false, QStringLiteral("IDLE"));
            vbox->addWidget(led_, 1);
        } else if (spec_.kind == QStringLiteral("Lcd")) {
            lcdLabel_ = new QLabel(QStringLiteral("0.000"), this);
            lcdLabel_->setAlignment(Qt::AlignCenter);
            lcdLabel_->setStyleSheet(QStringLiteral(
                "font-family: monospace; font-size: 22px; font-weight: 700; color: #4fc1ff; background: #16181c; border-radius: 4px; padding: 4px;"));
            vbox->addWidget(lcdLabel_, 1);
        } else if (spec_.kind == QStringLiteral("Slider")) {
            sliderValLabel_ = new QLabel(QStringLiteral("0.00 %1").arg(spec_.units), this);
            sliderValLabel_->setAlignment(Qt::AlignCenter);
            sliderValLabel_->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: 600; color: #4ec9b0; background: transparent;"));
            slider_ = new QSlider(Qt::Horizontal, this);
            slider_->setRange(0, 1000);
            slider_->setValue(500);
            vbox->addStretch();
            vbox->addWidget(sliderValLabel_);
            vbox->addWidget(slider_);
            vbox->addStretch();
            connect(slider_, &QSlider::valueChanged, this, [this](int pos) {
                const double val = spec_.minVal + (spec_.maxVal - spec_.minVal) * (pos / 1000.0);
                sliderValLabel_->setText(QStringLiteral("%1 %2").arg(val, 0, 'f', 2).arg(spec_.units));
                publishToDestination(val);
            });
        } else if (spec_.kind == QStringLiteral("Button")) {
            cmdBtn_ = new QPushButton(spec_.title, this);
            cmdBtn_->setMinimumHeight(32);
            cmdBtn_->setMaximumHeight(44);
            cmdBtn_->setStyleSheet(QStringLiteral(
                "QPushButton { background-color: #2c629e; color: #ffffff; border-radius: 3px; font-weight: 600; }"
                "QPushButton:hover { background-color: #3574b8; }"
                "QPushButton:pressed { background-color: #1f4b7a; }"));
            vbox->addStretch();
            vbox->addWidget(cmdBtn_);
            vbox->addStretch();
            connect(cmdBtn_, &QPushButton::clicked, this, [this]() {
                publishToDestination(1.0);
            });
        } else if (spec_.kind == QStringLiteral("MiniPlot")) {
            miniChart_ = new QChart();
            miniChart_->setMargins(QMargins(2, 2, 4, 2));
            miniChart_->setBackgroundRoundness(0);
            miniChart_->legend()->setVisible(false);
            miniChart_->setBackgroundBrush(QBrush(QColor(0x1b, 0x1d, 0x22)));
            miniChart_->setPlotAreaBackgroundVisible(true);
            miniChart_->setPlotAreaBackgroundBrush(QBrush(QColor(0x1b, 0x1d, 0x22)));

            QFont af;
            af.setPointSize(7);
            miniAxisX_ = new QValueAxis(miniChart_);
            miniAxisX_->setLabelsFont(af);
            miniAxisX_->setLabelsColor(QColor(0x9a, 0xa0, 0xaa));
            miniAxisX_->setGridLineColor(QColor(0x2e, 0x32, 0x3b));
            miniAxisX_->setLinePenColor(QColor(0x2e, 0x32, 0x3b));
            miniAxisX_->setTickCount(4);
            miniChart_->addAxis(miniAxisX_, Qt::AlignBottom);

            miniAxisY_ = new QValueAxis(miniChart_);
            miniAxisY_->setLabelsFont(af);
            miniAxisY_->setLabelsColor(QColor(0x9a, 0xa0, 0xaa));
            miniAxisY_->setGridLineColor(QColor(0x2e, 0x32, 0x3b));
            miniAxisY_->setLinePenColor(QColor(0x2e, 0x32, 0x3b));
            miniAxisY_->setTickCount(4);
            miniChart_->addAxis(miniAxisY_, Qt::AlignLeft);

            miniSeries_ = new QLineSeries(miniChart_);
            miniSeries_->setPen(QPen(QColor(0x4f, 0xc1, 0xff), 1.6));
            miniChart_->addSeries(miniSeries_);
            miniSeries_->attachAxis(miniAxisX_);
            miniSeries_->attachAxis(miniAxisY_);

            miniView_ = new QChartView(miniChart_, this);
            miniView_->setFrameShape(QFrame::NoFrame);
            vbox->addWidget(miniView_, 1);
            applyChartSettings();
        }

        updateBindingBadge();
        updateBorder();
    }

    DashboardItemSpec &spec() { return spec_; }
    const DashboardItemSpec &spec() const { return spec_; }

    void setGridConfig(bool snap, int gridSize) {
        snapToGrid_ = snap;
        gridSize_ = std::max(1, gridSize);
    }

    void setEditMode(bool edit) {
        editMode_ = edit;
        if (slider_) slider_->setAttribute(Qt::WA_TransparentForMouseEvents, edit);
        if (cmdBtn_) cmdBtn_->setAttribute(Qt::WA_TransparentForMouseEvents, edit);
        if (miniView_) miniView_->setAttribute(Qt::WA_TransparentForMouseEvents, edit);
        updateBorder();
        update();
    }

    void setSelected(bool sel) {
        selected_ = sel;
        updateBorder();
        update();
    }

    void applyChartSettings() {
        if (!miniView_) return;
        const bool aa = settings_ ? settings_->chartAntialiasing() : true;
        const bool gl = settings_ ? settings_->chartOpenGl() : false;
        miniView_->setRenderHint(QPainter::Antialiasing, aa);
        if (miniSeries_) miniSeries_->setUseOpenGL(gl);
    }

    void applySpecChanges() {
        titleLabel_->setText(spec_.title);
        setGeometry(spec_.x, spec_.y, std::max(110, spec_.w), std::max(68, spec_.h));
        if (gauge_) {
            gauge_->setRange(spec_.minVal, spec_.maxVal);
            gauge_->setUnits(spec_.units);
        }
        if (cmdBtn_) cmdBtn_->setText(spec_.title);
        updateBindingBadge();
    }

    // Update directly from DataBus (Designer live preview)
    void updateLiveValue() {
        if (!dataBus_ || spec_.sourceChannel.isEmpty() || !dataBus_->hasChannel(spec_.sourceChannel)) return;
        const auto st = dataBus_->channelStats(spec_.sourceChannel);
        applyScalarValue(st.latestValue);
        if (miniSeries_ && miniView_ && miniView_->isVisible()) {
            const auto pts = dataBus_->snapshot(spec_.sourceChannel, 240, 6.0);
            QList<QPointF> list;
            list.reserve(static_cast<qsizetype>(pts.size()));
            for (const auto &pt : pts) list.append(QPointF(pt.timestampSec, pt.value));
            applyPlotSeries(list);
        }
    }

    // Update from independent worker QThread snapshot (Runtime Window)
    void applyScalarValue(double val) {
        if (gauge_) gauge_->setValue(val);
        if (led_) {
            const bool active = val >= spec_.threshold;
            led_->setState(active, active ? QStringLiteral("ACTIVE (%1)").arg(val, 0, 'f', 2)
                                          : QStringLiteral("LOW (%1)").arg(val, 0, 'f', 2));
        }
        if (lcdLabel_) {
            lcdLabel_->setText(QStringLiteral("%1 %2").arg(val, 0, 'f', 3).arg(spec_.units));
        }
    }

    void applyPlotSeries(const QList<QPointF> &pts) {
        if (!miniSeries_ || pts.isEmpty()) return;
        miniSeries_->replace(pts);
        double yLo = pts.first().y(), yHi = pts.first().y();
        for (const auto &pt : pts) {
            yLo = std::min(yLo, pt.y());
            yHi = std::max(yHi, pt.y());
        }
        miniAxisX_->setRange(pts.first().x(), std::max(pts.first().x() + 0.05, pts.last().x()));
        const double pad = std::max(0.05, (yHi - yLo) * 0.12);
        miniAxisY_->setRange(yLo - pad, yHi + pad);
    }

signals:
    void clicked(const QString &tileId);
    void geometryEdited(const QString &tileId, int x, int y, int w, int h);
    void deleteRequested(const QString &tileId);

protected:
    void paintEvent(QPaintEvent *ev) override {
        QFrame::paintEvent(ev);
        if (!editMode_) return;

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Qt Designer selection handles
        if (selected_) {
            p.setBrush(QColor(0x4f, 0xc1, 0xff));
            p.setPen(QColor(0x16, 0x18, 0x1c));
            const int s = 6;
            p.drawRect(0, 0, s, s);
            p.drawRect(width() - s - 1, 0, s, s);
            p.drawRect(0, height() - s - 1, s, s);
            p.drawRect(width() - s - 1, height() - s - 1, s, s);
            p.drawRect(width() / 2 - s / 2, height() - s - 1, s, s);
            p.drawRect(width() - s - 1, height() / 2 - s / 2, s, s);
        }

        // Bottom-right diagonal resize grip
        p.setPen(QPen(selected_ ? QColor(0x4f, 0xc1, 0xff) : QColor(0x7c, 0x82, 0x8e), 1.3));
        p.drawLine(width() - 11, height() - 3, width() - 3, height() - 11);
        p.drawLine(width() - 7, height() - 3, width() - 3, height() - 7);
    }

    void mousePressEvent(QMouseEvent *ev) override {
        emit clicked(spec_.id);
        if (editMode_ && ev->button() == Qt::LeftButton) {
            raise();
            const QPoint pos = ev->pos();
            const bool nearRight = (width() - pos.x() <= 12);
            const bool nearBottom = (height() - pos.y() <= 12);
            if (nearRight && nearBottom) {
                resizeMode_ = ResizeCorner;
            } else if (nearRight) {
                resizeMode_ = ResizeRight;
            } else if (nearBottom) {
                resizeMode_ = ResizeBottom;
            } else {
                resizeMode_ = MoveTile;
            }
            dragStartGlobal_ = ev->globalPosition().toPoint();
            startGeom_ = geometry();
            ev->accept();
            return;
        }
        QFrame::mousePressEvent(ev);
    }

    void mouseMoveEvent(QMouseEvent *ev) override {
        if (!editMode_) {
            QFrame::mouseMoveEvent(ev);
            return;
        }
        if (resizeMode_ == None) {
            const QPoint pos = ev->pos();
            const bool nearRight = (width() - pos.x() <= 12);
            const bool nearBottom = (height() - pos.y() <= 12);
            if (nearRight && nearBottom) setCursor(Qt::SizeFDiagCursor);
            else if (nearRight) setCursor(Qt::SizeHorCursor);
            else if (nearBottom) setCursor(Qt::SizeVerCursor);
            else setCursor(Qt::OpenHandCursor);
            return;
        }

        const QPoint delta = ev->globalPosition().toPoint() - dragStartGlobal_;
        QRect g = startGeom_;
        if (resizeMode_ == MoveTile) {
            const int nx = snapCoord(startGeom_.x() + delta.x(), snapToGrid_, gridSize_);
            const int ny = snapCoord(startGeom_.y() + delta.y(), snapToGrid_, gridSize_);
            g.moveTo(nx, ny);
        } else {
            if (resizeMode_ == ResizeRight || resizeMode_ == ResizeCorner) {
                const int nw = std::max(110, snapCoord(startGeom_.width() + delta.x(), snapToGrid_, gridSize_));
                g.setWidth(nw);
            }
            if (resizeMode_ == ResizeBottom || resizeMode_ == ResizeCorner) {
                const int nh = std::max(68, snapCoord(startGeom_.height() + delta.y(), snapToGrid_, gridSize_));
                g.setHeight(nh);
            }
        }
        setGeometry(g);
        spec_.x = g.x();
        spec_.y = g.y();
        spec_.w = g.width();
        spec_.h = g.height();
        emit geometryEdited(spec_.id, spec_.x, spec_.y, spec_.w, spec_.h);
        ev->accept();
    }

    void mouseReleaseEvent(QMouseEvent *ev) override {
        resizeMode_ = None;
        QFrame::mouseReleaseEvent(ev);
    }

private:
    enum DragMode { None, MoveTile, ResizeRight, ResizeBottom, ResizeCorner };

    void updateBindingBadge() {
        const QString src = spec_.sourceChannel.section('/', -1);
        const QString dst = spec_.destinationChannel.section('/', -1);
        if (!src.isEmpty() && !dst.isEmpty()) {
            bindingBadge_->setText(QStringLiteral("%1 → %2").arg(src, dst));
        } else if (!src.isEmpty()) {
            bindingBadge_->setText(QStringLiteral("IN: %1").arg(src));
        } else if (!dst.isEmpty()) {
            bindingBadge_->setText(QStringLiteral("OUT: %1").arg(dst));
        } else {
            bindingBadge_->clear();
        }
    }

    void updateBorder() {
        if (editMode_ && selected_) {
            setStyleSheet(QStringLiteral(
                "DashboardTileWidget { background-color: #25282e; border: 2px solid #4fc1ff; border-radius: 5px; }"));
        } else if (editMode_) {
            setStyleSheet(QStringLiteral(
                "DashboardTileWidget { background-color: #25282e; border: 1px dashed #606674; border-radius: 5px; }"));
        } else {
            setStyleSheet(QStringLiteral(
                "DashboardTileWidget { background-color: #25282e; border: 1px solid #353a44; border-radius: 5px; }"));
        }
    }

    void publishToDestination(double val) {
        const QString dest = !spec_.destinationChannel.isEmpty() ? spec_.destinationChannel : spec_.sourceChannel;
        if (dataBus_ && !dest.isEmpty()) {
            dataBus_->publishSample(dest, dataBus_->elapsedSeconds(), val);
        }
        if (spec_.txCommandTemplate.isEmpty() || !transportMgr_) return;
        QString sid = spec_.targetSessionId;
        if (sid.isEmpty()) {
            const auto sess = transportMgr_->sessions();
            if (!sess.isEmpty()) sid = sess.first().id;
        }
        if (sid.isEmpty()) return;
        QString msg = spec_.txCommandTemplate;
        msg.replace(QStringLiteral("{{value}}"), QString::number(val, 'f', 3));
        if (!msg.endsWith('\n')) msg.append('\n');
        transportMgr_->sendToTransport(sid, msg.toUtf8());
    }

    DashboardItemSpec spec_;
    DataBus *dataBus_;
    TransportManager *transportMgr_;
    AppSettings *settings_ = nullptr;
    QLabel *titleLabel_ = nullptr;
    QLabel *bindingBadge_ = nullptr;
    RadialGaugeWidget *gauge_ = nullptr;
    LedIndicatorWidget *led_ = nullptr;
    QLabel *lcdLabel_ = nullptr;
    QSlider *slider_ = nullptr;
    QLabel *sliderValLabel_ = nullptr;
    QPushButton *cmdBtn_ = nullptr;

    QChart *miniChart_ = nullptr;
    QChartView *miniView_ = nullptr;
    QValueAxis *miniAxisX_ = nullptr;
    QValueAxis *miniAxisY_ = nullptr;
    QLineSeries *miniSeries_ = nullptr;

    bool editMode_ = true;
    bool selected_ = false;
    bool snapToGrid_ = true;
    int gridSize_ = 10;
    DragMode resizeMode_ = None;
    QPoint dragStartGlobal_;
    QRect startGeom_;
};

// ============================================================================
// DashboardRuntimeWorker — Runs on a dedicated independent QThread
// ============================================================================
class DashboardRuntimeWorker : public QObject {
    Q_OBJECT

public:
    DashboardRuntimeWorker(DataBus *dataBus,
                           const QStringList &scalarChannels,
                           const QStringList &plotChannels,
                           int intervalMs)
        : dataBus_(dataBus),
          scalarChannels_(scalarChannels),
          plotChannels_(plotChannels),
          intervalMs_(std::clamp(intervalMs, 16, 250)) {}

public slots:
    void startLoop() {
        timer_ = new QTimer(this);
        timer_->setInterval(intervalMs_);
        connect(timer_, &QTimer::timeout, this, &DashboardRuntimeWorker::pollOnce);
        timer_->start();
        emit workerStarted(reinterpret_cast<quintptr>(QThread::currentThreadId()));
    }

    void setPaused(bool paused) {
        if (!timer_) return;
        if (paused) timer_->stop();
        else timer_->start();
    }

    void stopLoop() {
        if (timer_) timer_->stop();
    }

signals:
    void workerStarted(quintptr threadId);
    void frameReady(const emb::ScalarMap &scalars, const emb::SeriesMap &series);

private slots:
    void pollOnce() {
        if (!dataBus_) return;
        ScalarMap scalars;
        for (const QString &uri : scalarChannels_) {
            if (!uri.isEmpty() && dataBus_->hasChannel(uri)) {
                scalars.insert(uri, dataBus_->channelStats(uri).latestValue);
            }
        }
        SeriesMap series;
        for (const QString &uri : plotChannels_) {
            if (!uri.isEmpty() && dataBus_->hasChannel(uri)) {
                const auto pts = dataBus_->snapshot(uri, 240, 6.0);
                QList<QPointF> list;
                list.reserve(static_cast<qsizetype>(pts.size()));
                for (const auto &pt : pts) list.append(QPointF(pt.timestampSec, pt.value));
                series.insert(uri, list);
            }
        }
        emit frameReady(scalars, series);
    }

private:
    DataBus *dataBus_;
    QStringList scalarChannels_;
    QStringList plotChannels_;
    int intervalMs_ = 33;
    QTimer *timer_ = nullptr;
};

// ============================================================================
// DashboardRuntimeWindow — Independent Top-Level Threaded Runtime Window
// ============================================================================
DashboardRuntimeWindow::DashboardRuntimeWindow(const QJsonObject &dashboardJson,
                                               DataBus *dataBus,
                                               TransportManager *transportMgr,
                                               AppSettings *settings,
                                               QWidget *parent)
    : QWidget(parent, Qt::Window),
      dataBus_(dataBus),
      transportMgr_(transportMgr),
      settings_(settings) {
    qRegisterMetaType<ScalarMap>("emb::ScalarMap");
    qRegisterMetaType<SeriesMap>("emb::SeriesMap");

    setWindowTitle(QStringLiteral("EmbWorkbench — Dashboard Runtime"));
    setAttribute(Qt::WA_DeleteOnClose);
    setStyleSheet(QStringLiteral("background-color: #181a1e; color: #d0d4dc;"));

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(6, 6, 6, 6);
    rootLayout->setSpacing(6);

    // Compact Runtime Control Strip
    auto *topBar = new QHBoxLayout();
    auto *pauseBtn = makeDashBtn(
        this,
        QStringLiteral("<rect x='6' y='4' width='4' height='16'/><rect x='14' y='4' width='4' height='16'/>"),
        QStringLiteral("#dcdcaa"),
        QStringLiteral("Pause / Resume Runtime Worker Thread"));
    pauseBtn->setCheckable(true);

    threadStatusLabel_ = new QLabel(QStringLiteral("Starting dedicated Dashboard Worker Thread..."), this);
    threadStatusLabel_->setStyleSheet(QStringLiteral("font-size: 8.5pt; font-weight: 600; color: #4ec9b0;"));

    auto *stopBtn = makeDashBtn(
        this,
        QStringLiteral("<rect x='6' y='6' width='12' height='12' rx='1.5' fill='#f16a6a'/>"),
        QStringLiteral("#f16a6a"),
        QStringLiteral("Stop & Close Runtime Window"));

    topBar->addWidget(pauseBtn);
    topBar->addWidget(stopBtn);
    topBar->addSpacing(8);
    topBar->addWidget(threadStatusLabel_, 1);
    rootLayout->addLayout(topBar);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(false);
    scroll->setFrameShape(QFrame::NoFrame);
    runtimeCanvas_ = new QWidget(scroll);
    runtimeCanvas_->setStyleSheet(QStringLiteral("background-color: #181a1e;"));

    int maxRight = 820;
    int maxBottom = 460;
    QStringList scalarChs;
    QStringList plotChs;

    const QJsonArray arr = dashboardJson.value(QStringLiteral("tiles")).toArray();
    for (const auto &v : arr) {
        const QJsonObject o = v.toObject();
        DashboardItemSpec s;
        s.id = o.value(QStringLiteral("id")).toString();
        s.kind = o.value(QStringLiteral("kind")).toString();
        s.title = o.value(QStringLiteral("title")).toString();
        s.sourceChannel = o.value(QStringLiteral("sourceChannel")).toString(o.value(QStringLiteral("channel")).toString());
        s.destinationChannel = o.value(QStringLiteral("destinationChannel")).toString();
        s.targetSessionId = o.value(QStringLiteral("targetSessionId")).toString();
        s.units = o.value(QStringLiteral("units")).toString();
        s.minVal = o.value(QStringLiteral("min")).toDouble(-2.0);
        s.maxVal = o.value(QStringLiteral("max")).toDouble(2.0);
        s.threshold = o.value(QStringLiteral("threshold")).toDouble(0.5);
        s.txCommandTemplate = o.value(QStringLiteral("cmd")).toString();
        s.x = o.value(QStringLiteral("x")).toInt(20);
        s.y = o.value(QStringLiteral("y")).toInt(20);
        s.w = o.value(QStringLiteral("w")).toInt(220);
        s.h = o.value(QStringLiteral("h")).toInt(160);

        maxRight = std::max(maxRight, s.x + s.w + 30);
        maxBottom = std::max(maxBottom, s.y + s.h + 30);

        auto *tile = new DashboardTileWidget(s, dataBus_, transportMgr_, settings_, runtimeCanvas_);
        tile->setEditMode(false);
        tile->show();
        runtimeTiles_.push_back(tile);

        if (!s.sourceChannel.isEmpty()) {
            if (!scalarChs.contains(s.sourceChannel)) scalarChs.append(s.sourceChannel);
            if (s.kind == QStringLiteral("MiniPlot") && !plotChs.contains(s.sourceChannel)) {
                plotChs.append(s.sourceChannel);
            }
        }
    }

    runtimeCanvas_->setFixedSize(maxRight, maxBottom);
    scroll->setWidget(runtimeCanvas_);
    rootLayout->addWidget(scroll, 1);
    resize(std::min(1280, maxRight + 24), std::min(820, maxBottom + 56));

    // Launch independent worker QThread
    workerThread_ = new QThread(this);
    const int fps = settings_ ? std::clamp(settings_->chartTargetFps(), 15, 60) : 30;
    auto *worker = new DashboardRuntimeWorker(dataBus_, scalarChs, plotChs, 1000 / fps);
    workerObj_ = worker;
    worker->moveToThread(workerThread_);

    connect(workerThread_, &QThread::started, worker, &DashboardRuntimeWorker::startLoop);
    connect(workerThread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &DashboardRuntimeWorker::workerStarted, this, [this](quintptr tid) {
        threadStatusLabel_->setText(
            QStringLiteral("LIVE RUNTIME  |  Independent Worker QThread (0x%1)  |  %2 Widgets")
                .arg(QString::number(tid, 16))
                .arg(runtimeTiles_.size()));
    });
    connect(worker, &DashboardRuntimeWorker::frameReady, this,
            [this](const ScalarMap &scalars, const SeriesMap &series) {
                for (auto *tile : runtimeTiles_) {
                    const QString &src = tile->spec().sourceChannel;
                    if (scalars.contains(src)) tile->applyScalarValue(scalars.value(src));
                    if (series.contains(src)) tile->applyPlotSeries(series.value(src));
                }
            });

    connect(pauseBtn, &QToolButton::toggled, worker, &DashboardRuntimeWorker::setPaused);
    connect(stopBtn, &QToolButton::clicked, this, &QWidget::close);

    workerThread_->start();
}

DashboardRuntimeWindow::~DashboardRuntimeWindow() {
    stopWorker();
}

void DashboardRuntimeWindow::closeEvent(QCloseEvent *event) {
    stopWorker();
    QWidget::closeEvent(event);
}

void DashboardRuntimeWindow::stopWorker() {
    if (workerThread_) {
        if (workerObj_) {
            QMetaObject::invokeMethod(workerObj_, "stopLoop", Qt::QueuedConnection);
        }
        workerThread_->quit();
        workerThread_->wait(1500);
        workerThread_ = nullptr;
        workerObj_ = nullptr;
    }
}

DashboardRuntimeWindow *DashboardRuntimeWindow::launchFromFile(const QString &jsonPath,
                                                               DataBus *dataBus,
                                                               TransportManager *transportMgr,
                                                               AppSettings *settings) {
    QFile f(jsonPath);
    if (!f.open(QIODevice::ReadOnly)) return nullptr;
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return nullptr;
    auto *win = new DashboardRuntimeWindow(doc.object(), dataBus, transportMgr, settings);
    win->setWindowTitle(QStringLiteral("EmbWorkbench Runtime — %1").arg(jsonPath.section('/', -1)));
    win->show();
    return win;
}

// ============================================================================
// DashboardModule — Qt UI Designer Builder
// ============================================================================
DashboardModule::DashboardModule(DataBus *dataBus,
                                 TransportManager *transportMgr,
                                 AppSettings *settings,
                                 QWidget *parent)
    : QObject(parent), dataBus_(dataBus), transportMgr_(transportMgr), settings_(settings) {
    // ---- Side Bar: Widget Toolbox & Qt Designer Property Inspector ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(8, 8, 8, 8);
    sbLayout->setSpacing(6);

    auto *palLbl = new QLabel(QStringLiteral("WIDGET TOOLBOX (DOUBLE-CLICK TO ADD)"), sbInner);
    palLbl->setStyleSheet(QStringLiteral("font-size: 10px; font-weight: 600; color: #9aa0aa;"));
    sbLayout->addWidget(palLbl);

    widgetPalette_ = new QListWidget(sbInner);
    widgetPalette_->setMaximumHeight(148);
    const QList<QPair<QString, QString>> items = {
        {QStringLiteral("Gauge"), QStringLiteral("Radial Gauge / Meter")},
        {QStringLiteral("Lcd"), QStringLiteral("Numeric LCD Readout")},
        {QStringLiteral("Led"), QStringLiteral("LED Status Indicator")},
        {QStringLiteral("MiniPlot"), QStringLiteral("Live QChart Waveform")},
        {QStringLiteral("Slider"), QStringLiteral("Control Slider (TX/Bus)")},
        {QStringLiteral("Button"), QStringLiteral("Command Push Button")}
    };
    for (const auto &it : items) {
        auto *w = new QListWidgetItem(it.second, widgetPalette_);
        w->setData(Qt::UserRole, it.first);
    }
    sbLayout->addWidget(widgetPalette_);

    auto *propGrp = new QGroupBox(QStringLiteral("Property && Binding Inspector"), sbInner);
    auto *form = new QFormLayout(propGrp);
    form->setSpacing(4);

    propTitleEdit_ = new QLineEdit(propGrp);
    propSourceCombo_ = new QComboBox(propGrp);
    propSourceCombo_->setEditable(true);
    propDestCombo_ = new QComboBox(propGrp);
    propDestCombo_->setEditable(true);
    propSessionCombo_ = new QComboBox(propGrp);
    propUnitsEdit_ = new QLineEdit(propGrp);

    propMinSpin_ = new QDoubleSpinBox(propGrp);
    propMinSpin_->setRange(-1e6, 1e6);
    propMaxSpin_ = new QDoubleSpinBox(propGrp);
    propMaxSpin_->setRange(-1e6, 1e6);
    propThreshSpin_ = new QDoubleSpinBox(propGrp);
    propThreshSpin_->setRange(-1e6, 1e6);

    propCmdEdit_ = new QLineEdit(propGrp);
    propCmdEdit_->setPlaceholderText(QStringLiteral("e.g. GAIN={{value}}"));

    // Geometry X/Y/W/H
    auto *xyRow = new QHBoxLayout();
    propXSpin_ = new QSpinBox(propGrp);
    propXSpin_->setRange(0, 2000);
    propXSpin_->setPrefix(QStringLiteral("X:"));
    propYSpin_ = new QSpinBox(propGrp);
    propYSpin_->setRange(0, 2000);
    propYSpin_->setPrefix(QStringLiteral("Y:"));
    xyRow->addWidget(propXSpin_);
    xyRow->addWidget(propYSpin_);

    auto *whRow = new QHBoxLayout();
    propWSpin_ = new QSpinBox(propGrp);
    propWSpin_->setRange(110, 1200);
    propWSpin_->setPrefix(QStringLiteral("W:"));
    propHSpin_ = new QSpinBox(propGrp);
    propHSpin_->setRange(68, 900);
    propHSpin_->setPrefix(QStringLiteral("H:"));
    whRow->addWidget(propWSpin_);
    whRow->addWidget(propHSpin_);

    auto *btnRow = new QHBoxLayout();
    auto *applyBtn = new QPushButton(QStringLiteral("Apply"), propGrp);
    auto *delBtn = new QPushButton(QStringLiteral("Delete"), propGrp);
    delBtn->setProperty("danger", true);
    btnRow->addWidget(applyBtn, 1);
    btnRow->addWidget(delBtn, 1);

    form->addRow(QStringLiteral("Title:"), propTitleEdit_);
    form->addRow(QStringLiteral("Source:"), propSourceCombo_);
    form->addRow(QStringLiteral("Destination:"), propDestCombo_);
    form->addRow(QStringLiteral("TX Session:"), propSessionCombo_);
    form->addRow(QStringLiteral("TX Cmd:"), propCmdEdit_);
    form->addRow(QStringLiteral("Units:"), propUnitsEdit_);
    form->addRow(QStringLiteral("Min:"), propMinSpin_);
    form->addRow(QStringLiteral("Max:"), propMaxSpin_);
    form->addRow(QStringLiteral("Threshold:"), propThreshSpin_);
    form->addRow(QStringLiteral("Position:"), xyRow);
    form->addRow(QStringLiteral("Size:"), whRow);
    form->addRow(btnRow);
    sbLayout->addWidget(propGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main View: Compact Icon Toolbar + Qt Designer Grid Canvas ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(5);

    auto *bar = new QHBoxLayout();
    bar->setSpacing(4);

    // Run in independent Window + QThread (Green Play Icon)
    runWinBtn_ = makeDashBtn(
        mainView_,
        QStringLiteral("<polygon points='6 4 20 12 6 20 6 4' fill='#4ec9b0'/>"),
        QStringLiteral("#4ec9b0"),
        QStringLiteral("Run Dashboard in Independent Window (Dedicated QThread)"));

    // Edit Mode Toggle (Pencil Icon)
    editModeBtn_ = makeDashBtn(
        mainView_,
        QStringLiteral("<path d='M12 20h9'/><path d='M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4Z'/>"),
        QStringLiteral("#4fc1ff"),
        QStringLiteral("Toggle Designer Edit Mode (Drag & Resize Widgets)"));
    editModeBtn_->setCheckable(true);
    editModeBtn_->setChecked(true);

    // Show Grid Toggle
    showGridBtn_ = makeDashBtn(
        mainView_,
        QStringLiteral("<rect x='3' y='3' width='18' height='18'/><line x1='3' y1='9' x2='21' y2='9'/><line x1='3' y1='15' x2='21' y2='15'/><line x1='9' y1='3' x2='9' y2='21'/><line x1='15' y1='3' x2='15' y2='21'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Show / Hide Designer Grid"));
    showGridBtn_->setCheckable(true);
    showGridBtn_->setChecked(settings_ ? settings_->dashboardShowGrid() : true);

    // Snap-to-Grid Toggle
    snapGridBtn_ = makeDashBtn(
        mainView_,
        QStringLiteral("<path d='M6 4v7a6 6 0 0 0 12 0V4'/><line x1='4' y1='4' x2='8' y2='4'/><line x1='16' y1='4' x2='20' y2='4'/>"),
        QStringLiteral("#dcdcaa"),
        QStringLiteral("Toggle Snap-to-Grid"));
    snapGridBtn_->setCheckable(true);
    snapGridBtn_->setChecked(settings_ ? settings_->dashboardSnapToGrid() : true);

    gridSizeSpin_ = new QSpinBox(mainView_);
    gridSizeSpin_->setRange(4, 40);
    gridSizeSpin_->setSingleStep(2);
    gridSizeSpin_->setSuffix(QStringLiteral("px"));
    gridSizeSpin_->setToolTip(QStringLiteral("Grid Spacing (px)"));
    gridSizeSpin_->setValue(settings_ ? settings_->dashboardGridSize() : 10);
    gridSizeSpin_->setFixedWidth(58);

    // Demo, Load, Save, Delete icons
    auto *demoBtn = makeDashBtn(
        mainView_,
        QStringLiteral("<polygon points='12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2'/>"),
        QStringLiteral("#dcdcaa"),
        QStringLiteral("Load Demo Front Panel"));
    auto *loadBtn = makeDashBtn(
        mainView_,
        QStringLiteral("<path d='M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Load Dashboard (.dashboard.json)"));
    auto *saveBtn = makeDashBtn(
        mainView_,
        QStringLiteral("<path d='M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z'/><polyline points='17 21 17 13 7 13 7 21'/><polyline points='7 3 7 8 15 8'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Save Dashboard (.dashboard.json)"));
    auto *delToolBtn = makeDashBtn(
        mainView_,
        QStringLiteral("<polyline points='3 6 5 6 21 6'/><path d='M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6'/><path d='M10 11v6M14 11v6M9 6V4h6v2'/>"),
        QStringLiteral("#f16a6a"),
        QStringLiteral("Delete Selected Widget (Del)"));

    statusLabel_ = new QLabel(QStringLiteral("Designer Mode: Drag & resize widgets on grid; click Play to launch independent Runtime Window"), mainView_);
    statusLabel_->setStyleSheet(QStringLiteral("font-size: 8.5pt; color: #9aa0aa;"));

    bar->addWidget(runWinBtn_);
    bar->addWidget(editModeBtn_);
    bar->addSpacing(6);
    bar->addWidget(showGridBtn_);
    bar->addWidget(snapGridBtn_);
    bar->addWidget(gridSizeSpin_);
    bar->addSpacing(6);
    bar->addWidget(loadBtn);
    bar->addWidget(saveBtn);
    bar->addWidget(demoBtn);
    bar->addWidget(delToolBtn);
    bar->addSpacing(8);
    bar->addWidget(statusLabel_, 1);
    mainLayout->addLayout(bar);

    auto *canvasScroll = new QScrollArea(mainView_);
    canvasScroll->setWidgetResizable(false);
    canvas_ = new DesignerCanvasWidget(canvasScroll);
    canvas_->setFixedSize(1400, 840);
    canvasScroll->setWidget(canvas_);
    mainLayout->addWidget(canvasScroll, 1);

    auto *delShortcut = new QShortcut(QKeySequence::Delete, mainView_);
    connect(delShortcut, &QShortcut::activated, this, &DashboardModule::onDeleteSelectedTile);

    connect(widgetPalette_, &QListWidget::itemDoubleClicked, this, &DashboardModule::onAddWidgetFromPalette);
    connect(runWinBtn_, &QToolButton::clicked, this, &DashboardModule::launchRuntimeWindow);
    connect(editModeBtn_, &QToolButton::toggled, this, &DashboardModule::onEditModeToggled);
    connect(showGridBtn_, &QToolButton::toggled, this, [this](bool show) {
        if (settings_) settings_->setDashboardShowGrid(show);
        canvas_->setGridConfig(show, gridSizeSpin_->value());
    });
    connect(snapGridBtn_, &QToolButton::toggled, this, [this](bool snap) {
        if (settings_) settings_->setDashboardSnapToGrid(snap);
        for (auto *t : tiles_) t->setGridConfig(snap, gridSizeSpin_->value());
    });
    connect(gridSizeSpin_, &QSpinBox::valueChanged, this, [this](int px) {
        if (settings_) settings_->setDashboardGridSize(px);
        canvas_->setGridConfig(showGridBtn_->isChecked(), px);
        for (auto *t : tiles_) t->setGridConfig(snapGridBtn_->isChecked(), px);
    });

    connect(applyBtn, &QPushButton::clicked, this, &DashboardModule::onApplyTileProps);
    connect(delBtn, &QPushButton::clicked, this, &DashboardModule::onDeleteSelectedTile);
    connect(delToolBtn, &QToolButton::clicked, this, &DashboardModule::onDeleteSelectedTile);
    connect(demoBtn, &QToolButton::clicked, this, &DashboardModule::onLoadDemoPanel);
    connect(saveBtn, &QToolButton::clicked, this, &DashboardModule::onSaveDashboard);
    connect(loadBtn, &QToolButton::clicked, this, &DashboardModule::onLoadDashboard);

    connect(dataBus_, &DataBus::channelAdded, this, &DashboardModule::refreshChannelsAndSessions);
    connect(transportMgr_, &TransportManager::sessionsChanged, this, &DashboardModule::refreshChannelsAndSessions);
    if (settings_) {
        connect(settings_, &AppSettings::settingsChanged, this, &DashboardModule::applySettings);
    }

    applySettings();
    refreshChannelsAndSessions();
    onLoadDemoPanel();

    refreshTimer_ = new QTimer(this);
    refreshTimer_->setInterval(80);
    connect(refreshTimer_, &QTimer::timeout, this, &DashboardModule::onRefreshTick);
    refreshTimer_->start();
}

QString DashboardModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<rect x='3' y='3' width='8' height='8' rx='1.5'/>"
        "<rect x='13' y='3' width='8' height='5' rx='1.5'/>"
        "<rect x='13' y='10' width='8' height='11' rx='1.5'/>"
        "<rect x='3' y='13' width='8' height='8' rx='1.5'/>"
        "</svg>");
}

void DashboardModule::applySettings() {
    const bool showG = settings_ ? settings_->dashboardShowGrid() : showGridBtn_->isChecked();
    const bool snapG = settings_ ? settings_->dashboardSnapToGrid() : snapGridBtn_->isChecked();
    const int gSize = settings_ ? settings_->dashboardGridSize() : gridSizeSpin_->value();

    showGridBtn_->blockSignals(true);
    snapGridBtn_->blockSignals(true);
    gridSizeSpin_->blockSignals(true);
    showGridBtn_->setChecked(showG);
    snapGridBtn_->setChecked(snapG);
    gridSizeSpin_->setValue(gSize);
    showGridBtn_->blockSignals(false);
    snapGridBtn_->blockSignals(false);
    gridSizeSpin_->blockSignals(false);

    canvas_->setGridConfig(showG && editMode_, gSize);
    for (auto *t : tiles_) {
        t->setGridConfig(snapG, gSize);
        t->applyChartSettings();
    }
}

void DashboardModule::refreshChannelsAndSessions() {
    const QString prevSrc = propSourceCombo_->currentText();
    const QString prevDst = propDestCombo_->currentText();
    const QStringList uris = dataBus_->channelUris();

    propSourceCombo_->clear();
    propSourceCombo_->addItems(uris);
    propSourceCombo_->setEditText(prevSrc);

    propDestCombo_->clear();
    propDestCombo_->addItem(QString());
    propDestCombo_->addItems(uris);
    propDestCombo_->setEditText(prevDst);

    const QString prevSess = propSessionCombo_->currentData().toString();
    propSessionCombo_->clear();
    propSessionCombo_->addItem(QStringLiteral("(First Active Transport)"), QString());
    for (const auto &s : transportMgr_->sessions()) {
        propSessionCombo_->addItem(s.displayName, s.id);
    }
    const int idx = propSessionCombo_->findData(prevSess);
    if (idx >= 0) propSessionCombo_->setCurrentIndex(idx);
}

void DashboardModule::launchRuntimeWindow() {
    if (activeRuntimeWindow_) {
        activeRuntimeWindow_->close();
    }
    activeRuntimeWindow_ = new DashboardRuntimeWindow(toJson(), dataBus_, transportMgr_, settings_);
    activeRuntimeWindow_->show();
    activeRuntimeWindow_->raise();
    activeRuntimeWindow_->activateWindow();
}

void DashboardModule::addTile(const DashboardItemSpec &spec) {
    DashboardItemSpec s = spec;
    if (s.id.isEmpty()) s.id = QStringLiteral("tile_%1").arg(nextTileNum_++);
    auto *tile = new DashboardTileWidget(s, dataBus_, transportMgr_, settings_, canvas_);
    tile->setGridConfig(snapGridBtn_->isChecked(), gridSizeSpin_->value());
    tile->setEditMode(editMode_);
    tile->show();
    connect(tile, &DashboardTileWidget::clicked, this, &DashboardModule::onTileSelected);
    connect(tile, &DashboardTileWidget::geometryEdited, this, &DashboardModule::onTileGeometryChanged);
    tiles_.push_back(tile);
}

void DashboardModule::clearTiles() {
    for (auto *t : tiles_) t->deleteLater();
    tiles_.clear();
    selectedTileId_.clear();
}

void DashboardModule::onLoadDemoPanel() {
    clearTiles();
    addTile({QString(), QStringLiteral("Gauge"), QStringLiteral("Filtered Sensor Output"),
             QStringLiteral("sim://mcu/fir_filtered"), QString(), QString(), QStringLiteral("V"), -1.5, 1.5, 0.5, QString(), 20, 20, 240, 210});
    addTile({QString(), QStringLiteral("Lcd"), QStringLiteral("Acoustic DoA Azimuth"),
             QStringLiteral("dfsdm://doa/azimuth_deg"), QString(), QString(), QStringLiteral("deg"), 0, 360, 0, QString(), 280, 20, 240, 110});
    addTile({QString(), QStringLiteral("Led"), QStringLiteral("Peak Threshold Alert"),
             QStringLiteral("sim://mcu/fir_filtered"), QString(), QString(), QString(), -2, 2, 0.5, QString(), 280, 140, 240, 90});
    addTile({QString(), QStringLiteral("MiniPlot"), QStringLiteral("Flow Smoothed Signal"),
             QStringLiteral("flow://smoothed_signal"), QString(), QString(), QStringLiteral("V"), -2, 2, 0, QString(), 540, 20, 420, 210});
    addTile({QString(), QStringLiteral("Slider"), QStringLiteral("MCU Digital Gain Control"),
             QString(), QStringLiteral("dash://mcu_gain_db"), QString(), QStringLiteral("dB"), -12, 24, 0, QStringLiteral("{\"cmd\":\"dfsdm.gain\",\"db\":{{value}}}"), 20, 250, 460, 120});
    addTile({QString(), QStringLiteral("Button"), QStringLiteral("Trigger Hardware Capture"),
             QString(), QStringLiteral("dash://capture_trig"), QString(), QString(), 0, 1, 0, QStringLiteral("{\"cmd\":\"capture.start\"}"), 500, 250, 240, 120});
}

void DashboardModule::onAddWidgetFromPalette(QListWidgetItem *item) {
    if (!item) return;
    const QString kind = item->data(Qt::UserRole).toString();
    const int offset = (tiles_.size() % 6) * 30;
    const bool isControl = (kind == QStringLiteral("Slider") || kind == QStringLiteral("Button"));
    addTile({QString(), kind, kind + QStringLiteral(" Widget"),
             isControl ? QString() : QStringLiteral("sim://mcu/adc_raw"),
             isControl ? QStringLiteral("dash://ctrl_%1").arg(nextTileNum_) : QString(),
             QString(), QStringLiteral("u"), -2.0, 2.0, 0.5, QString(), 40 + offset, 40 + offset, 240, 170});
}

void DashboardModule::onTileSelected(const QString &tileId) {
    selectedTileId_ = tileId;
    for (auto *t : tiles_) {
        const bool match = (t->spec().id == tileId);
        t->setSelected(match);
        if (match) {
            propTitleEdit_->setText(t->spec().title);
            propSourceCombo_->setEditText(t->spec().sourceChannel);
            propDestCombo_->setEditText(t->spec().destinationChannel);
            const int sIdx = propSessionCombo_->findData(t->spec().targetSessionId);
            propSessionCombo_->setCurrentIndex(std::max(0, sIdx));
            propUnitsEdit_->setText(t->spec().units);
            propMinSpin_->setValue(t->spec().minVal);
            propMaxSpin_->setValue(t->spec().maxVal);
            propThreshSpin_->setValue(t->spec().threshold);
            propCmdEdit_->setText(t->spec().txCommandTemplate);
            propXSpin_->setValue(t->spec().x);
            propYSpin_->setValue(t->spec().y);
            propWSpin_->setValue(t->spec().w);
            propHSpin_->setValue(t->spec().h);
        }
    }
}

void DashboardModule::onTileGeometryChanged(const QString &tileId, int x, int y, int w, int h) {
    if (tileId != selectedTileId_) return;
    propXSpin_->blockSignals(true);
    propYSpin_->blockSignals(true);
    propWSpin_->blockSignals(true);
    propHSpin_->blockSignals(true);
    propXSpin_->setValue(x);
    propYSpin_->setValue(y);
    propWSpin_->setValue(w);
    propHSpin_->setValue(h);
    propXSpin_->blockSignals(false);
    propYSpin_->blockSignals(false);
    propWSpin_->blockSignals(false);
    propHSpin_->blockSignals(false);
}

void DashboardModule::onApplyTileProps() {
    for (auto *t : tiles_) {
        if (t->spec().id == selectedTileId_) {
            t->spec().title = propTitleEdit_->text().trimmed();
            t->spec().sourceChannel = propSourceCombo_->currentText().trimmed();
            t->spec().destinationChannel = propDestCombo_->currentText().trimmed();
            t->spec().targetSessionId = propSessionCombo_->currentData().toString();
            t->spec().units = propUnitsEdit_->text().trimmed();
            t->spec().minVal = propMinSpin_->value();
            t->spec().maxVal = propMaxSpin_->value();
            t->spec().threshold = propThreshSpin_->value();
            t->spec().txCommandTemplate = propCmdEdit_->text();
            t->spec().x = propXSpin_->value();
            t->spec().y = propYSpin_->value();
            t->spec().w = propWSpin_->value();
            t->spec().h = propHSpin_->value();
            t->applySpecChanges();
            break;
        }
    }
}

void DashboardModule::onDeleteSelectedTile() {
    for (int i = 0; i < tiles_.size(); ++i) {
        if (tiles_[i]->spec().id == selectedTileId_) {
            tiles_[i]->deleteLater();
            tiles_.removeAt(i);
            selectedTileId_.clear();
            break;
        }
    }
}

void DashboardModule::onEditModeToggled(bool editMode) {
    editMode_ = editMode;
    canvas_->setGridConfig(showGridBtn_->isChecked() && editMode_, gridSizeSpin_->value());
    for (auto *t : tiles_) t->setEditMode(editMode);
    statusLabel_->setText(editMode
                              ? QStringLiteral("Designer Mode: Drag & resize widgets on grid; click Play to launch independent Runtime Window")
                              : QStringLiteral("Inline Preview Mode (Controls Active) — click Play for dedicated threaded Runtime Window"));
}

void DashboardModule::onRefreshTick() {
    if (!mainView_->isVisible()) return;
    for (auto *t : tiles_) t->updateLiveValue();
}

QJsonObject DashboardModule::toJson() const {
    QJsonArray arr;
    for (const auto *t : tiles_) {
        const auto &s = t->spec();
        QJsonObject o;
        o[QStringLiteral("id")] = s.id;
        o[QStringLiteral("kind")] = s.kind;
        o[QStringLiteral("title")] = s.title;
        o[QStringLiteral("sourceChannel")] = s.sourceChannel;
        o[QStringLiteral("channel")] = s.sourceChannel; // backwards compatibility
        o[QStringLiteral("destinationChannel")] = s.destinationChannel;
        o[QStringLiteral("targetSessionId")] = s.targetSessionId;
        o[QStringLiteral("units")] = s.units;
        o[QStringLiteral("min")] = s.minVal;
        o[QStringLiteral("max")] = s.maxVal;
        o[QStringLiteral("threshold")] = s.threshold;
        o[QStringLiteral("cmd")] = s.txCommandTemplate;
        o[QStringLiteral("x")] = s.x;
        o[QStringLiteral("y")] = s.y;
        o[QStringLiteral("w")] = s.w;
        o[QStringLiteral("h")] = s.h;
        arr.append(o);
    }
    QJsonObject root;
    root[QStringLiteral("schemaVersion")] = 2;
    root[QStringLiteral("tiles")] = arr;
    return root;
}

void DashboardModule::fromJson(const QJsonObject &obj) {
    clearTiles();
    const QJsonArray arr = obj.value(QStringLiteral("tiles")).toArray();
    for (const auto &v : arr) {
        const QJsonObject o = v.toObject();
        DashboardItemSpec s;
        s.id = o.value(QStringLiteral("id")).toString();
        s.kind = o.value(QStringLiteral("kind")).toString();
        s.title = o.value(QStringLiteral("title")).toString();
        s.sourceChannel = o.value(QStringLiteral("sourceChannel")).toString(o.value(QStringLiteral("channel")).toString());
        s.destinationChannel = o.value(QStringLiteral("destinationChannel")).toString();
        s.targetSessionId = o.value(QStringLiteral("targetSessionId")).toString();
        s.units = o.value(QStringLiteral("units")).toString();
        s.minVal = o.value(QStringLiteral("min")).toDouble(-2.0);
        s.maxVal = o.value(QStringLiteral("max")).toDouble(2.0);
        s.threshold = o.value(QStringLiteral("threshold")).toDouble(0.5);
        s.txCommandTemplate = o.value(QStringLiteral("cmd")).toString();
        s.x = o.value(QStringLiteral("x")).toInt(20);
        s.y = o.value(QStringLiteral("y")).toInt(20);
        s.w = o.value(QStringLiteral("w")).toInt(220);
        s.h = o.value(QStringLiteral("h")).toInt(160);
        addTile(s);
    }
}

void DashboardModule::onSaveDashboard() {
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Save Custom Dashboard"), QStringLiteral("panel.dashboard.json"),
        QStringLiteral("Dashboard Files (*.dashboard.json *.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    }
}

void DashboardModule::onLoadDashboard() {
    const QString path = QFileDialog::getOpenFileName(
        mainView_, QStringLiteral("Load Custom Dashboard"), QString(),
        QStringLiteral("Dashboard Files (*.dashboard.json *.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const auto doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) fromJson(doc.object());
    }
}

} // namespace emb

#include "DashboardView.moc"
