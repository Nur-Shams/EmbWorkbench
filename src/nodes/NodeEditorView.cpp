#include "nodes/NodeEditorView.h"

#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsSceneMouseEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>
#include <functional>

namespace emb {

class NodeCardItem : public QGraphicsItem {
public:
    static constexpr double kWidth = 175.0;
    static constexpr double kHeight = 76.0;

    NodeCardItem(const FlowNode &node,
                 std::function<void(const QString &, double, double)> onMoved,
                 std::function<void(const QString &)> onSelected,
                 std::function<void(const QString &, bool)> onPortClicked)
        : nodeId_(node.id),
          type_(node.type),
          title_(node.title),
          display_(node.lastDisplay),
          hasIn_(node.hasInputPort),
          hasOut_(node.hasOutputPort),
          onMoved_(std::move(onMoved)),
          onSelected_(std::move(onSelected)),
          onPortClicked_(std::move(onPortClicked)) {
        setFlag(QGraphicsItem::ItemIsMovable);
        setFlag(QGraphicsItem::ItemIsSelectable);
        setFlag(QGraphicsItem::ItemSendsGeometryChanges);
        setPos(node.x, node.y);
    }

    QRectF boundingRect() const override { return QRectF(-10, -4, kWidth + 20, kHeight + 8); }

    QPointF inputPortScenePos() const { return mapToScene(QPointF(0.0, kHeight * 0.5)); }
    QPointF outputPortScenePos() const { return mapToScene(QPointF(kWidth, kHeight * 0.5)); }

    void setDisplayText(const QString &text) {
        display_ = text;
        update();
    }

    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override {
        p->setRenderHint(QPainter::Antialiasing, true);

        QColor headerCol(0x0e, 0x63, 0x9c); // blue inputs
        if (type_ == QStringLiteral("GainOffset") || type_ == QStringLiteral("LowpassIir")
            || type_ == QStringLiteral("Threshold")) {
            headerCol = QColor(0x6c, 0x4a, 0x9b); // purple DSP
        } else if (type_ == QStringLiteral("JsScript")) {
            headerCol = QColor(0xa6, 0x70, 0x16); // amber JS script
        } else if (!hasOut_) {
            headerCol = QColor(0x1f, 0x7a, 0x64); // teal outputs/probes
        }

        // Card body
        QRectF body(0, 0, kWidth, kHeight);
        p->setBrush(QColor(0x25, 0x25, 0x26));
        p->setPen(QPen(isSelected() ? QColor(0x4f, 0xc1, 0xff) : QColor(0x45, 0x45, 0x45),
                       isSelected() ? 2.2 : 1.2));
        p->drawRoundedRect(body, 6, 6);

        // Header strip
        QPainterPath hdrPath;
        hdrPath.addRoundedRect(QRectF(0, 0, kWidth, 24), 6, 6);
        p->fillPath(hdrPath, headerCol);
        p->fillRect(QRectF(0, 14, kWidth, 10), headerCol);

        // Title
        p->setPen(Qt::white);
        QFont f;
        f.setBold(true);
        f.setPointSize(9);
        p->setFont(f);
        p->drawText(QRectF(8, 2, kWidth - 16, 20), Qt::AlignVCenter | Qt::AlignLeft, title_);

        // Live value readout
        p->setPen(QColor(0xd4, 0xd4, 0xd4));
        f.setBold(false);
        f.setPointSize(9);
        p->setFont(f);
        p->drawText(QRectF(10, 28, kWidth - 20, kHeight - 32), Qt::AlignVCenter | Qt::AlignLeft,
                    display_.isEmpty() ? type_ : display_);

        // Input / Output ports
        if (hasIn_) {
            p->setBrush(QColor(0x4f, 0xc1, 0xff));
            p->setPen(QPen(QColor(0x1e, 0x1e, 0x1e), 1.5));
            p->drawEllipse(QPointF(0, kHeight * 0.5), 6.0, 6.0);
        }
        if (hasOut_) {
            p->setBrush(QColor(0x4e, 0xc9, 0xb0));
            p->setPen(QPen(QColor(0x1e, 0x1e, 0x1e), 1.5));
            p->drawEllipse(QPointF(kWidth, kHeight * 0.5), 6.0, 6.0);
        }
    }

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override {
        if (change == ItemPositionHasChanged && onMoved_) {
            const QPointF pt = value.toPointF();
            onMoved_(nodeId_, pt.x(), pt.y());
        }
        return QGraphicsItem::itemChange(change, value);
    }

    void mousePressEvent(QGraphicsSceneMouseEvent *ev) override {
        const QPointF lp = ev->pos();
        if (hasOut_ && QLineF(lp, QPointF(kWidth, kHeight * 0.5)).length() <= 11.0) {
            if (onPortClicked_) onPortClicked_(nodeId_, true);
            ev->accept();
            return;
        }
        if (hasIn_ && QLineF(lp, QPointF(0.0, kHeight * 0.5)).length() <= 11.0) {
            if (onPortClicked_) onPortClicked_(nodeId_, false);
            ev->accept();
            return;
        }
        if (onSelected_) onSelected_(nodeId_);
        QGraphicsItem::mousePressEvent(ev);
    }

private:
    QString nodeId_;
    QString type_;
    QString title_;
    QString display_;
    bool hasIn_ = true;
    bool hasOut_ = true;
    std::function<void(const QString &, double, double)> onMoved_;
    std::function<void(const QString &)> onSelected_;
    std::function<void(const QString &, bool)> onPortClicked_;
};

NodeFlowModule::NodeFlowModule(DataBus *dataBus,
                               TransportManager *transportMgr,
                               MqttClient *mqttClient,
                               QWidget *parent)
    : QObject(parent) {
    engine_ = new FlowEngine(dataBus, transportMgr, mqttClient, this);

    // ---- Side Bar: Palette + Inspector ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(8);

    auto *palLbl = new QLabel(QStringLiteral("NODE PALETTE (DOUBLE-CLICK TO ADD)"), sbInner);
    palLbl->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 600; color: #9e9e9e;"));
    sbLayout->addWidget(palLbl);

    paletteList_ = new QListWidget(sbInner);
    paletteList_->setMaximumHeight(210);
    const QList<QPair<QString, QString>> palette = {
        {QStringLiteral("DataBusIn"), QStringLiteral("[IN]  DataBus Channel")},
        {QStringLiteral("SignalGen"), QStringLiteral("[IN]  Signal Generator")},
        {QStringLiteral("GainOffset"), QStringLiteral("[DSP] Gain & Offset")},
        {QStringLiteral("LowpassIir"), QStringLiteral("[DSP] Lowpass Smooth")},
        {QStringLiteral("Threshold"), QStringLiteral("[DSP] Threshold Trigger")},
        {QStringLiteral("JsScript"), QStringLiteral("[JS]  Custom Script Node")},
        {QStringLiteral("DataBusOut"), QStringLiteral("[OUT] DataBus / Chart Sink")},
        {QStringLiteral("TransportTx"), QStringLiteral("[OUT] Serial / TCP / UDP TX")},
        {QStringLiteral("MqttPub"), QStringLiteral("[OUT] MQTT Publish")},
        {QStringLiteral("DebugProbe"), QStringLiteral("[OUT] Live Debug Probe")}
    };
    for (const auto &entry : palette) {
        auto *it = new QListWidgetItem(entry.second, paletteList_);
        it->setData(Qt::UserRole, entry.first);
    }
    sbLayout->addWidget(paletteList_);

    auto *inspGrp = new QGroupBox(QStringLiteral("Node Inspector"), sbInner);
    auto *iForm = new QFormLayout(inspGrp);
    iForm->setSpacing(5);
    inspectorHeader_ = new QLabel(QStringLiteral("Click a node to edit; click Green Out -> Blue In to wire."), inspGrp);
    inspectorHeader_->setWordWrap(true);
    inspectorHeader_->setStyleSheet(QStringLiteral("font-size: 11px; color: #9e9e9e;"));

    propTitleEdit_ = new QLineEdit(inspGrp);
    propPrimaryLabel_ = new QLabel(QStringLiteral("Param:"), inspGrp);
    propPrimaryEdit_ = new QLineEdit(inspGrp);
    propScriptEdit_ = new QPlainTextEdit(inspGrp);
    propScriptEdit_->setMaximumHeight(85);
    propScriptEdit_->setPlaceholderText(QStringLiteral("JS body: return x * 2.0;"));

    auto *applyPropBtn = new QPushButton(QStringLiteral("Apply Node Config"), inspGrp);
    auto *delNodeBtn = new QPushButton(QStringLiteral("Delete Selected Node"), inspGrp);
    delNodeBtn->setProperty("danger", true);

    iForm->addRow(inspectorHeader_);
    iForm->addRow(QStringLiteral("Title:"), propTitleEdit_);
    iForm->addRow(propPrimaryLabel_, propPrimaryEdit_);
    iForm->addRow(QStringLiteral("JS Code:"), propScriptEdit_);
    iForm->addRow(applyPropBtn);
    iForm->addRow(delNodeBtn);
    sbLayout->addWidget(inspGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main View: Toolbar + Interactive QGraphicsView Canvas ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(6);

    auto *bar = new QHBoxLayout();
    runBtn_ = new QPushButton(QStringLiteral("Stop Flow Engine"), mainView_);
    runBtn_->setCheckable(true);
    runBtn_->setChecked(true);
    auto *exampleBtn = new QPushButton(QStringLiteral("Load Example Flow"), mainView_);
    exampleBtn->setProperty("secondary", true);
    auto *saveBtn = new QPushButton(QStringLiteral("Save .flow.json"), mainView_);
    saveBtn->setProperty("secondary", true);
    auto *loadBtn = new QPushButton(QStringLiteral("Load .flow.json"), mainView_);
    loadBtn->setProperty("secondary", true);
    auto *clearBtn = new QPushButton(QStringLiteral("Clear Canvas"), mainView_);
    clearBtn->setProperty("danger", true);

    bar->addWidget(runBtn_);
    bar->addWidget(exampleBtn);
    bar->addStretch();
    bar->addWidget(saveBtn);
    bar->addWidget(loadBtn);
    bar->addWidget(clearBtn);
    mainLayout->addLayout(bar);

    scene_ = new QGraphicsScene(this);
    scene_->setSceneRect(0, 0, 1400, 900);
    scene_->setBackgroundBrush(QBrush(QColor(0x1e, 0x1e, 0x1e)));

    view_ = new QGraphicsView(scene_, mainView_);
    view_->setRenderHint(QPainter::Antialiasing, true);
    view_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    view_->setDragMode(QGraphicsView::RubberBandDrag);
    mainLayout->addWidget(view_, 1);

    // Wiring
    connect(paletteList_, &QListWidget::itemDoubleClicked, this, &NodeFlowModule::onAddPaletteNode);
    connect(applyPropBtn, &QPushButton::clicked, this, &NodeFlowModule::onApplyNodeProps);
    connect(delNodeBtn, &QPushButton::clicked, this, &NodeFlowModule::onDeleteSelectedNode);
    connect(exampleBtn, &QPushButton::clicked, engine_, &FlowEngine::loadExampleFlow);
    connect(clearBtn, &QPushButton::clicked, engine_, &FlowEngine::clear);
    connect(saveBtn, &QPushButton::clicked, this, &NodeFlowModule::onSaveFlow);
    connect(loadBtn, &QPushButton::clicked, this, &NodeFlowModule::onLoadFlow);
    connect(runBtn_, &QPushButton::toggled, this, [this](bool on) {
        engine_->setRunning(on);
        runBtn_->setText(on ? QStringLiteral("Stop Flow Engine") : QStringLiteral("Start Flow Engine"));
    });

    connect(engine_, &FlowEngine::graphChanged, this, &NodeFlowModule::rebuildScene);
    connect(engine_, &FlowEngine::valuesUpdated, this, &NodeFlowModule::updateNodeDisplays);

    engine_->loadExampleFlow();
    engine_->setRunning(true);
}

QString NodeFlowModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<rect x='3' y='4' width='6' height='6' rx='1.5'/>"
        "<rect x='15' y='4' width='6' height='6' rx='1.5'/>"
        "<rect x='9' y='15' width='6' height='6' rx='1.5'/>"
        "<path d='M9 7h6M6 10v3a2 2 0 0 0 2 2h1M18 10v3a2 2 0 0 1-2 2h-1'/>"
        "</svg>");
}

void NodeFlowModule::rebuildScene() {
    scene_->clear();
    nodeItems_.clear();
    edgeItems_.clear();

    // Subtle engineering grid lines
    QPen gridPen(QColor(0x2a, 0x2a, 0x2a), 1);
    for (int x = 0; x <= 1400; x += 28) scene_->addLine(x, 0, x, 900, gridPen)->setZValue(-10);
    for (int y = 0; y <= 900; y += 28) scene_->addLine(0, y, 1400, y, gridPen)->setZValue(-10);

    for (const auto &node : engine_->nodes()) {
        auto *item = new NodeCardItem(
            node,
            [this](const QString &id, double nx, double ny) {
                if (auto *n = engine_->findNode(id)) {
                    n->x = nx;
                    n->y = ny;
                }
                rebuildWires();
            },
            [this](const QString &id) { onNodeSelected(id); },
            [this](const QString &id, bool isOutput) {
                if (isOutput) {
                    pendingWireSourceId_ = id;
                    inspectorHeader_->setText(QStringLiteral("Wiring from %1 — click a Blue Input port.").arg(id));
                } else if (!pendingWireSourceId_.isEmpty()) {
                    engine_->addEdge(pendingWireSourceId_, id);
                    pendingWireSourceId_.clear();
                }
            });
        scene_->addItem(item);
        nodeItems_.insert(node.id, item);
    }

    rebuildWires();
    if (view_) {
        view_->horizontalScrollBar()->setValue(0);
        view_->verticalScrollBar()->setValue(0);
    }
}

void NodeFlowModule::rebuildWires() {
    for (auto *w : edgeItems_) {
        scene_->removeItem(w);
        delete w;
    }
    edgeItems_.clear();

    for (const auto &e : engine_->edges()) {
        auto *src = nodeItems_.value(e.fromNodeId);
        auto *dst = nodeItems_.value(e.toNodeId);
        if (!src || !dst) continue;

        const QPointF p1 = src->outputPortScenePos();
        const QPointF p2 = dst->inputPortScenePos();
        const double dx = std::max(50.0, std::abs(p2.x() - p1.x()) * 0.5);

        QPainterPath path(p1);
        path.cubicTo(QPointF(p1.x() + dx, p1.y()), QPointF(p2.x() - dx, p2.y()), p2);

        auto *wire = scene_->addPath(path, QPen(QColor(0x4f, 0xc1, 0xff), 2.2));
        wire->setZValue(-1);
        edgeItems_.push_back(wire);
    }
}

void NodeFlowModule::updateNodeDisplays() {
    for (const auto &n : engine_->nodes()) {
        if (auto *item = nodeItems_.value(n.id)) {
            item->setDisplayText(n.lastDisplay);
        }
    }
}

void NodeFlowModule::onAddPaletteNode(QListWidgetItem *item) {
    if (!item) return;
    const QString type = item->data(Qt::UserRole).toString();
    const int offset = (engine_->nodes().size() % 8) * 32;
    engine_->addNode(type, 100 + offset, 120 + offset);
}

void NodeFlowModule::onNodeSelected(const QString &nodeId) {
    selectedNodeId_ = nodeId;
    FlowNode *n = engine_->findNode(nodeId);
    if (!n) return;

    inspectorHeader_->setText(QStringLiteral("Editing %1 (%2)").arg(n->id, n->type));
    propTitleEdit_->setText(n->title);
    propScriptEdit_->setPlainText(n->params.value(QStringLiteral("code")).toString());

    if (n->type == QStringLiteral("DataBusIn") || n->type == QStringLiteral("DataBusOut")) {
        propPrimaryLabel_->setText(QStringLiteral("Channel:"));
        propPrimaryEdit_->setText(n->params.value(QStringLiteral("channel")).toString());
    } else if (n->type == QStringLiteral("SignalGen")) {
        propPrimaryLabel_->setText(QStringLiteral("Freq (Hz):"));
        propPrimaryEdit_->setText(n->params.value(QStringLiteral("freqHz")).toString());
    } else if (n->type == QStringLiteral("GainOffset")) {
        propPrimaryLabel_->setText(QStringLiteral("Gain:"));
        propPrimaryEdit_->setText(n->params.value(QStringLiteral("gain")).toString());
    } else if (n->type == QStringLiteral("LowpassIir")) {
        propPrimaryLabel_->setText(QStringLiteral("Alpha (0-1):"));
        propPrimaryEdit_->setText(n->params.value(QStringLiteral("alpha")).toString());
    } else if (n->type == QStringLiteral("Threshold")) {
        propPrimaryLabel_->setText(QStringLiteral("Threshold:"));
        propPrimaryEdit_->setText(n->params.value(QStringLiteral("threshold")).toString());
    } else if (n->type == QStringLiteral("MqttPub")) {
        propPrimaryLabel_->setText(QStringLiteral("Topic:"));
        propPrimaryEdit_->setText(n->params.value(QStringLiteral("topic")).toString());
    } else if (n->type == QStringLiteral("TransportTx")) {
        propPrimaryLabel_->setText(QStringLiteral("Session ID:"));
        propPrimaryEdit_->setText(n->params.value(QStringLiteral("sessionId")).toString());
    } else {
        propPrimaryLabel_->setText(QStringLiteral("Param:"));
        propPrimaryEdit_->clear();
    }
}

void NodeFlowModule::onApplyNodeProps() {
    FlowNode *n = engine_->findNode(selectedNodeId_);
    if (!n) return;
    n->title = propTitleEdit_->text().trimmed();
    const QString v = propPrimaryEdit_->text().trimmed();
    if (n->type == QStringLiteral("DataBusIn") || n->type == QStringLiteral("DataBusOut")) {
        n->params[QStringLiteral("channel")] = v;
    } else if (n->type == QStringLiteral("SignalGen")) {
        n->params[QStringLiteral("freqHz")] = v.toDouble();
    } else if (n->type == QStringLiteral("GainOffset")) {
        n->params[QStringLiteral("gain")] = v.toDouble();
    } else if (n->type == QStringLiteral("LowpassIir")) {
        n->params[QStringLiteral("alpha")] = v.toDouble();
    } else if (n->type == QStringLiteral("Threshold")) {
        n->params[QStringLiteral("threshold")] = v.toDouble();
    } else if (n->type == QStringLiteral("MqttPub")) {
        n->params[QStringLiteral("topic")] = v;
    } else if (n->type == QStringLiteral("TransportTx")) {
        n->params[QStringLiteral("sessionId")] = v;
    } else if (n->type == QStringLiteral("JsScript")) {
        n->params[QStringLiteral("code")] = propScriptEdit_->toPlainText();
    }
    rebuildScene();
}

void NodeFlowModule::onDeleteSelectedNode() {
    if (!selectedNodeId_.isEmpty()) {
        engine_->removeNode(selectedNodeId_);
        selectedNodeId_.clear();
    }
}

void NodeFlowModule::onSaveFlow() {
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Save Node Flow"), QStringLiteral("embedded.flow.json"),
        QStringLiteral("Flow Files (*.flow.json *.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(engine_->toJson()).toJson(QJsonDocument::Indented));
    }
}

void NodeFlowModule::onLoadFlow() {
    const QString path = QFileDialog::getOpenFileName(
        mainView_, QStringLiteral("Load Node Flow"), QString(),
        QStringLiteral("Flow Files (*.flow.json *.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const auto doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) engine_->fromJson(doc.object());
    }
}

} // namespace emb
