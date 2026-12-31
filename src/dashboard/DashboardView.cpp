#include "dashboard/DashboardView.h"

#include "qcustomplot.h"

#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QSlider>
#include <QVBoxLayout>
#include <cmath>
#include <numbers>

namespace emb {

// ---- Custom-painted Radial Gauge ----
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
        if (side < 40) return;
        const QRectF arcRect((width() - side) * 0.5, (height() - side) * 0.5 + 4, side, side);

        // Background track (240 deg sweep from 210 deg to -30 deg)
        p.setPen(QPen(QColor(0x3c, 0x3c, 0x3c), 10, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, -30 * 16, 240 * 16);

        const double norm = qBound(0.0, (val_ - min_) / (max_ - min_), 1.0);
        const QColor valCol = (norm > 0.85) ? QColor(0xf4, 0x47, 0x47)
                                            : (norm > 0.65 ? QColor(0xdc, 0xdc, 0xaa) : QColor(0x4e, 0xc9, 0xb0));
        p.setPen(QPen(valCol, 10, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, 210 * 16, -static_cast<int>(norm * 240.0 * 16.0));

        // Center value text
        p.setPen(QColor(0xff, 0xff, 0xff));
        QFont f = font();
        f.setBold(true);
        f.setPointSize(14);
        p.setFont(f);
        p.drawText(rect().adjusted(0, 8, 0, -10), Qt::AlignCenter, QString::number(val_, 'f', 2));

        f.setBold(false);
        f.setPointSize(9);
        p.setFont(f);
        p.setPen(QColor(0x9e, 0x9e, 0x9e));
        p.drawText(rect().adjusted(0, 0, 0, -6), Qt::AlignBottom | Qt::AlignHCenter, units_);
    }

private:
    double min_ = -2.0, max_ = 2.0, val_ = 0.0;
    QString units_;
};

// ---- Custom-painted Glowing LED ----
class LedIndicatorWidget : public QWidget {
public:
    explicit LedIndicatorWidget(QWidget *parent = nullptr) : QWidget(parent) {}
    void setState(bool on, const QString &label) { on_ = on; label_ = label; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QPointF c(width() * 0.5, height() * 0.45);
        const double r = std::min(width(), height()) * 0.24;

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
        p.setPen(QPen(on_ ? QColor(0x4e, 0xc9, 0xb0) : QColor(0x55, 0x55, 0x55), 2.0));
        p.drawEllipse(c, r, r);

        p.setPen(QColor(0xd4, 0xd4, 0xd4));
        p.drawText(rect().adjusted(4, 0, -4, -6), Qt::AlignBottom | Qt::AlignHCenter, label_);
    }

private:
    bool on_ = false;
    QString label_;
};

// ---- Draggable Front-Panel Tile Container ----
class DashboardTileWidget : public QFrame {
    Q_OBJECT

public:
    DashboardTileWidget(const DashboardItemSpec &spec,
                        DataBus *bus,
                        TransportManager *transportMgr,
                        QWidget *parent)
        : QFrame(parent), spec_(spec), dataBus_(bus), transportMgr_(transportMgr) {
        setGeometry(spec_.x, spec_.y, spec_.w, spec_.h);
        setFrameShape(QFrame::StyledPanel);
        setStyleSheet(QStringLiteral(
            "DashboardTileWidget { background-color: #252526; border: 1px solid #3c3c3c; border-radius: 6px; }"));

        auto *vbox = new QVBoxLayout(this);
        vbox->setContentsMargins(10, 8, 10, 8);
        vbox->setSpacing(4);

        titleLabel_ = new QLabel(spec_.title, this);
        titleLabel_->setStyleSheet(QStringLiteral("font-weight: 600; font-size: 12px; color: #cccccc; background: transparent;"));
        vbox->addWidget(titleLabel_);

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
                "font-family: monospace; font-size: 26px; font-weight: 700; color: #4fc1ff; background: #1a1a1a; border-radius: 4px; padding: 6px;"));
            vbox->addWidget(lcdLabel_, 1);
        } else if (spec_.kind == QStringLiteral("Slider")) {
            sliderValLabel_ = new QLabel(QStringLiteral("0.00 %1").arg(spec_.units), this);
            sliderValLabel_->setAlignment(Qt::AlignCenter);
            sliderValLabel_->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: 600; color: #4ec9b0; background: transparent;"));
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
                if (!spec_.channelUri.isEmpty()) {
                    dataBus_->publishSample(spec_.channelUri, dataBus_->elapsedSeconds(), val);
                }
                sendCommand(val);
            });
        } else if (spec_.kind == QStringLiteral("Button")) {
            cmdBtn_ = new QPushButton(spec_.title, this);
            cmdBtn_->setMinimumHeight(44);
            cmdBtn_->setStyleSheet(QStringLiteral(
                "QPushButton { background-color: #0e639c; color: #ffffff; border-radius: 4px; font-weight: 600; }"
                "QPushButton:hover { background-color: #1177bb; }"
                "QPushButton:pressed { background-color: #094771; }"));
            vbox->addStretch();
            vbox->addWidget(cmdBtn_);
            vbox->addStretch();
            connect(cmdBtn_, &QPushButton::clicked, this, [this]() {
                if (!spec_.channelUri.isEmpty()) {
                    dataBus_->publishSample(spec_.channelUri, dataBus_->elapsedSeconds(), 1.0);
                }
                sendCommand(1.0);
            });
        } else if (spec_.kind == QStringLiteral("MiniPlot")) {
            miniPlot_ = new QCustomPlot(this);
            miniPlot_->setBackground(QBrush(QColor(0x1e, 0x1e, 0x1e)));
            miniPlot_->axisRect()->setBackground(QBrush(QColor(0x1e, 0x1e, 0x1e)));
            miniPlot_->xAxis->setTickLabelColor(QColor(0x9e, 0x9e, 0x9e));
            miniPlot_->yAxis->setTickLabelColor(QColor(0x9e, 0x9e, 0x9e));
            miniPlot_->xAxis->grid()->setPen(QPen(QColor(0x33, 0x33, 0x33)));
            miniPlot_->yAxis->grid()->setPen(QPen(QColor(0x33, 0x33, 0x33)));
            auto *g = miniPlot_->addGraph();
            g->setPen(QPen(QColor(0x4f, 0xc1, 0xff), 1.8));
            vbox->addWidget(miniPlot_, 1);
        }
    }

    DashboardItemSpec &spec() { return spec_; }
    const DashboardItemSpec &spec() const { return spec_; }

    void setEditMode(bool edit) { editMode_ = edit; updateBorder(); }
    void setSelected(bool sel) { selected_ = sel; updateBorder(); }

    void applySpecChanges() {
        titleLabel_->setText(spec_.title);
        if (gauge_) { gauge_->setRange(spec_.minVal, spec_.maxVal); gauge_->setUnits(spec_.units); }
        if (cmdBtn_) { cmdBtn_->setText(spec_.title); }
    }

    void updateLiveValue() {
        if (spec_.channelUri.isEmpty() || !dataBus_->hasChannel(spec_.channelUri)) return;
        const auto st = dataBus_->channelStats(spec_.channelUri);
        if (gauge_) gauge_->setValue(st.latestValue);
        if (led_) {
            const bool active = st.latestValue >= spec_.threshold;
            led_->setState(active, active ? QStringLiteral("ACTIVE (%1)").arg(st.latestValue, 0, 'f', 2)
                                          : QStringLiteral("LOW (%1)").arg(st.latestValue, 0, 'f', 2));
        }
        if (lcdLabel_) {
            lcdLabel_->setText(QStringLiteral("%1 %2").arg(st.latestValue, 0, 'f', 3).arg(spec_.units));
        }
        if (miniPlot_ && miniPlot_->isVisible()) {
            const auto pts = dataBus_->snapshot(spec_.channelUri, 300, 6.0);
            if (!pts.empty()) {
                QVector<double> xs, ys;
                xs.reserve(static_cast<qsizetype>(pts.size()));
                ys.reserve(static_cast<qsizetype>(pts.size()));
                for (const auto &pt : pts) { xs.push_back(pt.timestampSec); ys.push_back(pt.value); }
                miniPlot_->graph(0)->setData(xs, ys, true);
                miniPlot_->rescaleAxes();
                miniPlot_->replot(QCustomPlot::rpQueuedReplot);
            }
        }
    }

signals:
    void clicked(const QString &tileId);

protected:
    void mousePressEvent(QMouseEvent *ev) override {
        emit clicked(spec_.id);
        if (editMode_ && ev->button() == Qt::LeftButton) {
            dragging_ = true;
            dragOffset_ = ev->pos();
            raise();
            ev->accept();
            return;
        }
        QFrame::mousePressEvent(ev);
    }

    void mouseMoveEvent(QMouseEvent *ev) override {
        if (editMode_ && dragging_) {
            const QPoint raw = mapToParent(ev->pos() - dragOffset_);
            // Snap to 10px LabVIEW grid
            const int sx = std::max(0, (raw.x() / 10) * 10);
            const int sy = std::max(0, (raw.y() / 10) * 10);
            move(sx, sy);
            spec_.x = sx;
            spec_.y = sy;
            ev->accept();
            return;
        }
        QFrame::mouseMoveEvent(ev);
    }

    void mouseReleaseEvent(QMouseEvent *ev) override {
        dragging_ = false;
        QFrame::mouseReleaseEvent(ev);
    }

private:
    void updateBorder() {
        if (editMode_ && selected_) {
            setStyleSheet(QStringLiteral(
                "DashboardTileWidget { background-color: #252526; border: 2px solid #4fc1ff; border-radius: 6px; }"));
        } else if (editMode_) {
            setStyleSheet(QStringLiteral(
                "DashboardTileWidget { background-color: #252526; border: 1px dashed #666666; border-radius: 6px; }"));
        } else {
            setStyleSheet(QStringLiteral(
                "DashboardTileWidget { background-color: #252526; border: 1px solid #3c3c3c; border-radius: 6px; }"));
        }
    }

    void sendCommand(double val) {
        if (spec_.txCommandTemplate.isEmpty() || !transportMgr_) return;
        const auto sess = transportMgr_->sessions();
        if (sess.isEmpty()) return;
        QString msg = spec_.txCommandTemplate;
        msg.replace(QStringLiteral("{{value}}"), QString::number(val, 'f', 3));
        if (!msg.endsWith('\n')) msg.append('\n');
        transportMgr_->sendToTransport(sess.first().id, msg.toUtf8());
    }

    DashboardItemSpec spec_;
    DataBus *dataBus_;
    TransportManager *transportMgr_;
    QLabel *titleLabel_ = nullptr;
    RadialGaugeWidget *gauge_ = nullptr;
    LedIndicatorWidget *led_ = nullptr;
    QLabel *lcdLabel_ = nullptr;
    QSlider *slider_ = nullptr;
    QLabel *sliderValLabel_ = nullptr;
    QPushButton *cmdBtn_ = nullptr;
    QCustomPlot *miniPlot_ = nullptr;

    bool editMode_ = false;
    bool selected_ = false;
    bool dragging_ = false;
    QPoint dragOffset_;
};

// ============================================================================
// DashboardModule
// ============================================================================
DashboardModule::DashboardModule(DataBus *dataBus, TransportManager *transportMgr, QWidget *parent)
    : QObject(parent), dataBus_(dataBus), transportMgr_(transportMgr) {
    // ---- Side Bar: Widget Toolbox & Property Inspector ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(8);

    auto *palLbl = new QLabel(QStringLiteral("WIDGET LIBRARY (DOUBLE-CLICK)"), sbInner);
    palLbl->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 600; color: #9e9e9e;"));
    sbLayout->addWidget(palLbl);

    widgetPalette_ = new QListWidget(sbInner);
    widgetPalette_->setMaximumHeight(165);
    const QList<QPair<QString, QString>> items = {
        {QStringLiteral("Gauge"), QStringLiteral("Radial Gauge / Meter")},
        {QStringLiteral("Lcd"), QStringLiteral("Numeric LCD Readout")},
        {QStringLiteral("Led"), QStringLiteral("LED Status Indicator")},
        {QStringLiteral("MiniPlot"), QStringLiteral("Live Waveform Tile")},
        {QStringLiteral("Slider"), QStringLiteral("Control Slider (TX/Bus)")},
        {QStringLiteral("Button"), QStringLiteral("Command Push Button")}
    };
    for (const auto &it : items) {
        auto *w = new QListWidgetItem(it.second, widgetPalette_);
        w->setData(Qt::UserRole, it.first);
    }
    sbLayout->addWidget(widgetPalette_);

    auto *propGrp = new QGroupBox(QStringLiteral("Selected Widget Properties"), sbInner);
    auto *form = new QFormLayout(propGrp);
    form->setSpacing(5);
    propTitleEdit_ = new QLineEdit(propGrp);
    propChannelEdit_ = new QLineEdit(propGrp);
    propUnitsEdit_ = new QLineEdit(propGrp);
    propMinSpin_ = new QDoubleSpinBox(propGrp);
    propMinSpin_->setRange(-1e6, 1e6);
    propMaxSpin_ = new QDoubleSpinBox(propGrp);
    propMaxSpin_->setRange(-1e6, 1e6);
    propCmdEdit_ = new QLineEdit(propGrp);
    propCmdEdit_->setPlaceholderText(QStringLiteral("e.g. GAIN={{value}}"));

    auto *applyBtn = new QPushButton(QStringLiteral("Apply Properties"), propGrp);
    auto *delBtn = new QPushButton(QStringLiteral("Delete Widget"), propGrp);
    delBtn->setProperty("danger", true);

    form->addRow(QStringLiteral("Title:"), propTitleEdit_);
    form->addRow(QStringLiteral("Channel:"), propChannelEdit_);
    form->addRow(QStringLiteral("Units:"), propUnitsEdit_);
    form->addRow(QStringLiteral("Min:"), propMinSpin_);
    form->addRow(QStringLiteral("Max:"), propMaxSpin_);
    form->addRow(QStringLiteral("TX Cmd:"), propCmdEdit_);
    form->addRow(applyBtn);
    form->addRow(delBtn);
    sbLayout->addWidget(propGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main View: Toolbar + LabVIEW Front-Panel Canvas ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(6);

    auto *bar = new QHBoxLayout();
    editModeBtn_ = new QPushButton(QStringLiteral("Mode: RUN (Click for Edit)"), mainView_);
    editModeBtn_->setCheckable(true);
    auto *demoBtn = new QPushButton(QStringLiteral("Load Demo Panel"), mainView_);
    demoBtn->setProperty("secondary", true);
    auto *saveBtn = new QPushButton(QStringLiteral("Save .dashboard.json"), mainView_);
    saveBtn->setProperty("secondary", true);
    auto *loadBtn = new QPushButton(QStringLiteral("Load .dashboard.json"), mainView_);
    loadBtn->setProperty("secondary", true);

    bar->addWidget(editModeBtn_);
    bar->addWidget(demoBtn);
    bar->addStretch();
    bar->addWidget(saveBtn);
    bar->addWidget(loadBtn);
    mainLayout->addLayout(bar);

    auto *canvasScroll = new QScrollArea(mainView_);
    canvasScroll->setWidgetResizable(false);
    canvas_ = new QWidget(canvasScroll);
    canvas_->setFixedSize(1280, 760);
    canvas_->setStyleSheet(QStringLiteral("background-color: #1a1a1c;"));
    canvasScroll->setWidget(canvas_);
    mainLayout->addWidget(canvasScroll, 1);

    connect(widgetPalette_, &QListWidget::itemDoubleClicked, this, &DashboardModule::onAddWidgetFromPalette);
    connect(editModeBtn_, &QPushButton::toggled, this, &DashboardModule::onEditModeToggled);
    connect(applyBtn, &QPushButton::clicked, this, &DashboardModule::onApplyTileProps);
    connect(delBtn, &QPushButton::clicked, this, &DashboardModule::onDeleteSelectedTile);
    connect(demoBtn, &QPushButton::clicked, this, &DashboardModule::onLoadDemoPanel);
    connect(saveBtn, &QPushButton::clicked, this, &DashboardModule::onSaveDashboard);
    connect(loadBtn, &QPushButton::clicked, this, &DashboardModule::onLoadDashboard);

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

void DashboardModule::addTile(const DashboardItemSpec &spec) {
    DashboardItemSpec s = spec;
    if (s.id.isEmpty()) s.id = QStringLiteral("tile_%1").arg(nextTileNum_++);
    auto *tile = new DashboardTileWidget(s, dataBus_, transportMgr_, canvas_);
    tile->setEditMode(editMode_);
    tile->show();
    connect(tile, &DashboardTileWidget::clicked, this, &DashboardModule::onTileSelected);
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
             QStringLiteral("sim://mcu/fir_filtered"), QStringLiteral("V"), -1.5, 1.5, 0.5, QString(), 20, 20, 240, 210});
    addTile({QString(), QStringLiteral("Lcd"), QStringLiteral("Acoustic DoA Azimuth"),
             QStringLiteral("dfsdm://doa/azimuth_deg"), QStringLiteral("deg"), 0, 360, 0, QString(), 280, 20, 240, 110});
    addTile({QString(), QStringLiteral("Led"), QStringLiteral("Peak Threshold Alert"),
             QStringLiteral("sim://mcu/fir_filtered"), QString(), -2, 2, 0.5, QString(), 280, 140, 240, 90});
    addTile({QString(), QStringLiteral("MiniPlot"), QStringLiteral("Flow Smoothed Signal"),
             QStringLiteral("flow://smoothed_signal"), QStringLiteral("V"), -2, 2, 0, QString(), 540, 20, 420, 210});
    addTile({QString(), QStringLiteral("Slider"), QStringLiteral("MCU Digital Gain Control"),
             QStringLiteral("dash://mcu_gain_db"), QStringLiteral("dB"), -12, 24, 0, QStringLiteral("{\"cmd\":\"dfsdm.gain\",\"db\":{{value}}}"), 20, 250, 460, 120});
    addTile({QString(), QStringLiteral("Button"), QStringLiteral("Trigger Hardware Capture"),
             QStringLiteral("dash://capture_trig"), QString(), 0, 1, 0, QStringLiteral("{\"cmd\":\"capture.start\"}"), 500, 250, 240, 120});
}

void DashboardModule::onAddWidgetFromPalette(QListWidgetItem *item) {
    if (!item) return;
    const QString kind = item->data(Qt::UserRole).toString();
    const int offset = (tiles_.size() % 6) * 30;
    addTile({QString(), kind, kind + QStringLiteral(" Widget"), QStringLiteral("sim://mcu/adc_raw"),
             QStringLiteral("u"), -2.0, 2.0, 0.5, QString(), 40 + offset, 40 + offset, 240, 170});
}

void DashboardModule::onTileSelected(const QString &tileId) {
    selectedTileId_ = tileId;
    for (auto *t : tiles_) {
        const bool match = (t->spec().id == tileId);
        t->setSelected(match);
        if (match) {
            propTitleEdit_->setText(t->spec().title);
            propChannelEdit_->setText(t->spec().channelUri);
            propUnitsEdit_->setText(t->spec().units);
            propMinSpin_->setValue(t->spec().minVal);
            propMaxSpin_->setValue(t->spec().maxVal);
            propCmdEdit_->setText(t->spec().txCommandTemplate);
        }
    }
}

void DashboardModule::onApplyTileProps() {
    for (auto *t : tiles_) {
        if (t->spec().id == selectedTileId_) {
            t->spec().title = propTitleEdit_->text().trimmed();
            t->spec().channelUri = propChannelEdit_->text().trimmed();
            t->spec().units = propUnitsEdit_->text().trimmed();
            t->spec().minVal = propMinSpin_->value();
            t->spec().maxVal = propMaxSpin_->value();
            t->spec().txCommandTemplate = propCmdEdit_->text();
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
    editModeBtn_->setText(editMode ? QStringLiteral("Mode: EDIT (Drag Tiles)")
                                   : QStringLiteral("Mode: RUN (Click for Edit)"));
    for (auto *t : tiles_) t->setEditMode(editMode);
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
        o[QStringLiteral("channel")] = s.channelUri;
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
        s.channelUri = o.value(QStringLiteral("channel")).toString();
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
