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
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSvgRenderer>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

namespace emb {

namespace {
QIcon makeFlowIcon(const QString &svgBody, const QString &colorHex) {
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

QToolButton *makeIconToolBtn(QWidget *parent, const QString &svgBody, const QString &colorHex, const QString &tip) {
    auto *btn = new QToolButton(parent);
    btn->setIcon(makeFlowIcon(svgBody, colorHex));
    btn->setIconSize(QSize(16, 16));
    btn->setFixedSize(26, 24);
    btn->setToolTip(tip);
    btn->setAutoRaise(false);
    return btn;
}
} // namespace

class NodeCardItem : public QGraphicsItem {
public:
    NodeCardItem(const FlowNode &node,
                 bool editMode,
                 std::function<void(const QString &, double, double)> onMoved,
                 std::function<void(const QString &, double, double)> onResized,
                 std::function<void(const QString &)> onSelected,
                 std::function<void(const QString &, bool)> onPortClicked,
                 std::function<void(const QString &)> onDeleteClicked)
        : nodeId_(node.id),
          type_(node.type),
          title_(node.title),
          display_(node.lastDisplay),
          width_(std::clamp(node.width, 130.0, 420.0)),
          height_(std::clamp(node.height, 58.0, 260.0)),
          hasIn_(node.hasInputPort),
          hasOut_(node.hasOutputPort),
          editMode_(editMode),
          onMoved_(std::move(onMoved)),
          onResized_(std::move(onResized)),
          onSelected_(std::move(onSelected)),
          onPortClicked_(std::move(onPortClicked)),
          onDeleteClicked_(std::move(onDeleteClicked)) {
        setFlag(QGraphicsItem::ItemIsMovable, editMode_);
        setFlag(QGraphicsItem::ItemIsSelectable, true);
        setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);
        setAcceptHoverEvents(true);
        setPos(node.x, node.y);
    }

    QRectF boundingRect() const override { return QRectF(-10, -4, width_ + 20, height_ + 8); }

    QPointF inputPortScenePos() const { return mapToScene(QPointF(0.0, height_ * 0.5)); }
    QPointF outputPortScenePos() const { return mapToScene(QPointF(width_, height_ * 0.5)); }

    void setEditMode(bool edit) {
        editMode_ = edit;
        setFlag(QGraphicsItem::ItemIsMovable, editMode_);
        update();
    }

    void setDisplayText(const QString &text) {
        display_ = text;
        update();
    }

    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override {
        p->setRenderHint(QPainter::Antialiasing, true);

        const auto info = FlowEngine::infoForType(type_);
        const QColor headerCol(info.accentHex);

        // Card body
        QRectF body(0, 0, width_, height_);
        p->setBrush(QColor(0x25, 0x28, 0x2e));
        p->setPen(QPen(isSelected() ? QColor(0x4f, 0xc1, 0xff) : QColor(0x45, 0x4a, 0x54),
                       isSelected() ? 2.0 : 1.1));
        p->drawRoundedRect(body, 5, 5);

        // Header strip
        QPainterPath hdrPath;
        hdrPath.addRoundedRect(QRectF(0, 0, width_, 22), 5, 5);
        p->fillPath(hdrPath, headerCol);
        p->fillRect(QRectF(0, 12, width_, 10), headerCol);

        // Title
        p->setPen(Qt::white);
        QFont f;
        f.setBold(true);
        f.setPointSize(8);
        p->setFont(f);
        const double titleRightPad = editMode_ ? 24.0 : 8.0;
        p->drawText(QRectF(7, 1, width_ - 7 - titleRightPad, 20), Qt::AlignVCenter | Qt::AlignLeft, title_);

        // Top-right Delete (x) button in Edit Mode
        if (editMode_) {
            const QRectF delRect = deleteButtonRect();
            p->setPen(Qt::NoPen);
            p->setBrush(hoverDelete_ ? QColor(0xe0, 0x48, 0x48) : QColor(0, 0, 0, 65));
            p->drawRoundedRect(delRect, 3, 3);
            p->setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap));
            p->drawLine(delRect.topLeft() + QPointF(4, 4), delRect.bottomRight() - QPointF(4, 4));
            p->drawLine(delRect.topRight() + QPointF(-4, 4), delRect.bottomLeft() + QPointF(4, -4));
        }

        // Category badge + live readout
        p->setPen(QColor(0xd4, 0xd8, 0xe0));
        f.setBold(false);
        f.setPointSize(8);
        p->setFont(f);
        p->drawText(QRectF(8, 25, width_ - 16, height_ - 31),
                    Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap,
                    display_.isEmpty() ? type_ : display_);

        // Bottom-right resize grip in Edit Mode
        if (editMode_) {
            p->setPen(QPen(hoverResize_ ? QColor(0x4f, 0xc1, 0xff) : QColor(0x7c, 0x82, 0x8e), 1.3));
            p->drawLine(QPointF(width_ - 10, height_ - 3), QPointF(width_ - 3, height_ - 10));
            p->drawLine(QPointF(width_ - 6, height_ - 3), QPointF(width_ - 3, height_ - 6));
        }

        // Input / Output ports
        if (hasIn_) {
            p->setBrush(QColor(0x4f, 0xc1, 0xff));
            p->setPen(QPen(QColor(0x1a, 0x1c, 0x20), 1.4));
            p->drawEllipse(QPointF(0, height_ * 0.5), 5.5, 5.5);
        }
        if (hasOut_) {
            p->setBrush(QColor(0x4e, 0xc9, 0xb0));
            p->setPen(QPen(QColor(0x1a, 0x1c, 0x20), 1.4));
            p->drawEllipse(QPointF(width_, height_ * 0.5), 5.5, 5.5);
        }
    }

protected:
    QRectF deleteButtonRect() const { return QRectF(width_ - 19, 3, 16, 16); }
    QRectF resizeGripRect() const { return QRectF(width_ - 14, height_ - 14, 14, 14); }

    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override {
        if (change == ItemPositionHasChanged && onMoved_) {
            const QPointF pt = value.toPointF();
            onMoved_(nodeId_, pt.x(), pt.y());
        }
        return QGraphicsItem::itemChange(change, value);
    }

    void hoverMoveEvent(QGraphicsSceneHoverEvent *ev) override {
        if (!editMode_) {
            setCursor(Qt::ArrowCursor);
            return;
        }
        const bool d = deleteButtonRect().contains(ev->pos());
        const bool r = resizeGripRect().contains(ev->pos());
        if (d != hoverDelete_ || r != hoverResize_) {
            hoverDelete_ = d;
            hoverResize_ = r;
            update();
        }
        if (r) setCursor(Qt::SizeFDiagCursor);
        else if (d) setCursor(Qt::PointingHandCursor);
        else setCursor(Qt::OpenHandCursor);
    }

    void hoverLeaveEvent(QGraphicsSceneHoverEvent *) override {
        hoverDelete_ = false;
        hoverResize_ = false;
        setCursor(Qt::ArrowCursor);
        update();
    }

    void mousePressEvent(QGraphicsSceneMouseEvent *ev) override {
        const QPointF lp = ev->pos();
        if (editMode_ && deleteButtonRect().contains(lp)) {
            if (onDeleteClicked_) onDeleteClicked_(nodeId_);
            ev->accept();
            return;
        }
        if (editMode_ && resizeGripRect().contains(lp)) {
            resizing_ = true;
            resizeStartScene_ = ev->scenePos();
            resizeStartSize_ = QSizeF(width_, height_);
            ev->accept();
            return;
        }
        if (hasOut_ && QLineF(lp, QPointF(width_, height_ * 0.5)).length() <= 11.0) {
            if (onPortClicked_) onPortClicked_(nodeId_, true);
            ev->accept();
            return;
        }
        if (hasIn_ && QLineF(lp, QPointF(0.0, height_ * 0.5)).length() <= 11.0) {
            if (onPortClicked_) onPortClicked_(nodeId_, false);
            ev->accept();
            return;
        }
        if (onSelected_) onSelected_(nodeId_);
        QGraphicsItem::mousePressEvent(ev);
    }

    void mouseMoveEvent(QGraphicsSceneMouseEvent *ev) override {
        if (resizing_) {
            const QPointF delta = ev->scenePos() - resizeStartScene_;
            prepareGeometryChange();
            width_ = std::clamp(resizeStartSize_.width() + delta.x(), 130.0, 420.0);
            height_ = std::clamp(resizeStartSize_.height() + delta.y(), 58.0, 260.0);
            update();
            if (onResized_) onResized_(nodeId_, width_, height_);
            ev->accept();
            return;
        }
        QGraphicsItem::mouseMoveEvent(ev);
    }

    void mouseReleaseEvent(QGraphicsSceneMouseEvent *ev) override {
        if (resizing_) {
            resizing_ = false;
            ev->accept();
            return;
        }
        QGraphicsItem::mouseReleaseEvent(ev);
    }

private:
    QString nodeId_;
    QString type_;
    QString title_;
    QString display_;
    double width_ = 178.0;
    double height_ = 78.0;
    bool hasIn_ = true;
    bool hasOut_ = true;
    bool editMode_ = true;
    bool hoverDelete_ = false;
    bool hoverResize_ = false;
    bool resizing_ = false;
    QPointF resizeStartScene_;
    QSizeF resizeStartSize_;
    std::function<void(const QString &, double, double)> onMoved_;
    std::function<void(const QString &, double, double)> onResized_;
    std::function<void(const QString &)> onSelected_;
    std::function<void(const QString &, bool)> onPortClicked_;
    std::function<void(const QString &)> onDeleteClicked_;
};

NodeFlowModule::NodeFlowModule(DataBus *dataBus,
                               TransportManager *transportMgr,
                               MqttClient *mqttClient,
                               QWidget *parent)
    : QObject(parent) {
    engine_ = new FlowEngine(dataBus, transportMgr, mqttClient, this);

    // ---- Side Bar: Grouped Node-RED Palette + Inspector ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(8, 8, 8, 8);
    sbLayout->setSpacing(6);

    auto *palLbl = new QLabel(QStringLiteral("NODE-RED PALETTE (DOUBLE-CLICK TO ADD)"), sbInner);
    palLbl->setStyleSheet(QStringLiteral("font-size: 10px; font-weight: 600; color: #9aa0aa;"));
    sbLayout->addWidget(palLbl);

    paletteSearch_ = new QLineEdit(sbInner);
    paletteSearch_->setPlaceholderText(QStringLiteral("Filter nodes (e.g. matrix, mqtt, fir)..."));
    sbLayout->addWidget(paletteSearch_);

    paletteTree_ = new QTreeWidget(sbInner);
    paletteTree_->setHeaderHidden(true);
    paletteTree_->setIndentation(14);
    paletteTree_->setMinimumHeight(250);
    paletteTree_->setMaximumHeight(340);

    QHash<QString, QTreeWidgetItem *> catItems;
    const QStringList catOrder = {
        QStringLiteral("Common"),
        QStringLiteral("Network & I/O"),
        QStringLiteral("Function & Logic"),
        QStringLiteral("Parser & Data"),
        QStringLiteral("Math & Matrix (Eigen)"),
        QStringLiteral("Signal Processing (DSP)"),
    };
    for (const QString &cat : catOrder) {
        auto *grp = new QTreeWidgetItem(paletteTree_, {cat});
        QFont gf = grp->font(0);
        gf.setBold(true);
        grp->setFont(0, gf);
        grp->setExpanded(true);
        catItems.insert(cat, grp);
    }
    for (const auto &info : FlowEngine::nodeCatalog()) {
        auto *parentGrp = catItems.value(info.category);
        if (!parentGrp) {
            parentGrp = new QTreeWidgetItem(paletteTree_, {info.category});
            catItems.insert(info.category, parentGrp);
        }
        auto *child = new QTreeWidgetItem(parentGrp, {info.label});
        child->setData(0, Qt::UserRole, info.type);
        // Color dot icon
        QPixmap dot(10, 10);
        dot.fill(Qt::transparent);
        QPainter dp(&dot);
        dp.setRenderHint(QPainter::Antialiasing, true);
        dp.setPen(Qt::NoPen);
        dp.setBrush(QColor(info.accentHex));
        dp.drawRoundedRect(1, 1, 8, 8, 2, 2);
        child->setIcon(0, QIcon(dot));
    }
    sbLayout->addWidget(paletteTree_);

    auto *inspGrp = new QGroupBox(QStringLiteral("Node Inspector"), sbInner);
    auto *iForm = new QFormLayout(inspGrp);
    iForm->setSpacing(4);
    inspectorHeader_ = new QLabel(QStringLiteral("Select node to edit. Click Green Out -> Blue In to wire."), inspGrp);
    inspectorHeader_->setWordWrap(true);
    inspectorHeader_->setStyleSheet(QStringLiteral("font-size: 10px; color: #9aa0aa;"));

    propTitleEdit_ = new QLineEdit(inspGrp);

    auto *sizeRow = new QHBoxLayout();
    propWidthSpin_ = new QSpinBox(inspGrp);
    propWidthSpin_->setRange(130, 420);
    propWidthSpin_->setValue(178);
    propWidthSpin_->setSuffix(QStringLiteral("w"));
    propHeightSpin_ = new QSpinBox(inspGrp);
    propHeightSpin_->setRange(58, 260);
    propHeightSpin_->setValue(78);
    propHeightSpin_->setSuffix(QStringLiteral("h"));
    sizeRow->addWidget(propWidthSpin_);
    sizeRow->addWidget(propHeightSpin_);

    propPrimaryLabel_ = new QLabel(QStringLiteral("Param 1:"), inspGrp);
    propPrimaryEdit_ = new QLineEdit(inspGrp);
    propSecondaryLabel_ = new QLabel(QStringLiteral("Param 2:"), inspGrp);
    propSecondaryEdit_ = new QLineEdit(inspGrp);

    propScriptEdit_ = new QPlainTextEdit(inspGrp);
    propScriptEdit_->setMaximumHeight(68);
    propScriptEdit_->setPlaceholderText(QStringLiteral("JS body: return x * 2.0;"));

    auto *btnRow = new QHBoxLayout();
    auto *applyPropBtn = new QPushButton(QStringLiteral("Apply"), inspGrp);
    auto *delNodeBtn = new QPushButton(QStringLiteral("Delete"), inspGrp);
    delNodeBtn->setProperty("danger", true);
    btnRow->addWidget(applyPropBtn, 1);
    btnRow->addWidget(delNodeBtn, 1);

    iForm->addRow(inspectorHeader_);
    iForm->addRow(QStringLiteral("Title:"), propTitleEdit_);
    iForm->addRow(QStringLiteral("Size:"), sizeRow);
    iForm->addRow(propPrimaryLabel_, propPrimaryEdit_);
    iForm->addRow(propSecondaryLabel_, propSecondaryEdit_);
    iForm->addRow(QStringLiteral("JS Code:"), propScriptEdit_);
    iForm->addRow(btnRow);
    sbLayout->addWidget(inspGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main View: Compact SVG Icon Toolbar + QGraphicsView Canvas ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(5);

    auto *bar = new QHBoxLayout();
    bar->setSpacing(4);

    // Play / Stop Flow Engine (icon button)
    runBtn_ = new QToolButton(mainView_);
    runBtn_->setCheckable(true);
    runBtn_->setChecked(true);
    runBtn_->setFixedSize(28, 24);
    runBtn_->setIconSize(QSize(16, 16));
    updateRunButtonVisual(true);

    // Edit Mode (drag / resize / delete grips)
    editModeBtn_ = makeIconToolBtn(
        mainView_,
        QStringLiteral("<path d='M12 20h9'/><path d='M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4Z'/>"),
        QStringLiteral("#4fc1ff"),
        QStringLiteral("Edit Mode: Drag, Resize & Delete Nodes"));
    editModeBtn_->setCheckable(true);
    editModeBtn_->setChecked(true);

    // Load Example Flow
    auto *exampleBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<polygon points='12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2'/>"),
        QStringLiteral("#dcdcaa"),
        QStringLiteral("Load Example Flow (DSP + Eigen Matrix)"));

    // Save Flow
    auto *saveBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<path d='M19 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h11l5 5v11a2 2 0 0 1-2 2z'/><polyline points='17 21 17 13 7 13 7 21'/><polyline points='7 3 7 8 15 8'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Save Flow (.flow.json)"));

    // Load Flow
    auto *loadBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<path d='M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Load Flow (.flow.json)"));

    // Zoom In / Out / Reset
    auto *zoomInBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<circle cx='11' cy='11' r='7'/><line x1='21' y1='21' x2='16.65' y2='16.65'/><line x1='11' y1='8' x2='11' y2='14'/><line x1='8' y1='11' x2='14' y2='11'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Zoom In"));
    auto *zoomOutBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<circle cx='11' cy='11' r='7'/><line x1='21' y1='21' x2='16.65' y2='16.65'/><line x1='8' y1='11' x2='14' y2='11'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Zoom Out"));
    auto *zoomResetBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<polyline points='1 4 1 10 7 10'/><path d='M3.51 15a9 9 0 1 0 2.13-9.36L1 10'/>"),
        QStringLiteral("#d0d4dc"),
        QStringLiteral("Reset Zoom (100%)"));

    // Delete Selected Node
    auto *deleteBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<polyline points='3 6 5 6 21 6'/><path d='M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6'/><path d='M10 11v6M14 11v6M9 6V4h6v2'/>"),
        QStringLiteral("#f16a6a"),
        QStringLiteral("Delete Selected Node (Del)"));

    // Clear Canvas
    auto *clearBtn = makeIconToolBtn(
        mainView_,
        QStringLiteral("<rect x='3' y='3' width='18' height='18' rx='2'/><line x1='9' y1='9' x2='15' y2='15'/><line x1='15' y1='9' x2='9' y2='15'/>"),
        QStringLiteral("#f16a6a"),
        QStringLiteral("Clear Entire Flow Canvas"));

    statusLabel_ = new QLabel(QStringLiteral("Flow Running  |  Edit Mode: Drag corners to resize, click × to delete"), mainView_);
    statusLabel_->setStyleSheet(QStringLiteral("font-size: 8.5pt; color: #4ec9b0;"));

    bar->addWidget(runBtn_);
    bar->addWidget(editModeBtn_);
    bar->addSpacing(6);
    bar->addWidget(loadBtn);
    bar->addWidget(saveBtn);
    bar->addWidget(exampleBtn);
    bar->addSpacing(6);
    bar->addWidget(zoomInBtn);
    bar->addWidget(zoomOutBtn);
    bar->addWidget(zoomResetBtn);
    bar->addSpacing(6);
    bar->addWidget(deleteBtn);
    bar->addWidget(clearBtn);
    bar->addSpacing(10);
    bar->addWidget(statusLabel_, 1);
    mainLayout->addLayout(bar);

    scene_ = new QGraphicsScene(this);
    scene_->setSceneRect(0, 0, 1800, 1100);
    scene_->setBackgroundBrush(QBrush(QColor(0x1b, 0x1d, 0x22)));

    view_ = new QGraphicsView(scene_, mainView_);
    view_->setRenderHint(QPainter::Antialiasing, true);
    view_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    view_->setDragMode(QGraphicsView::RubberBandDrag);
    mainLayout->addWidget(view_, 1);

    // Keyboard Delete shortcut
    auto *delShortcut = new QShortcut(QKeySequence::Delete, view_);
    connect(delShortcut, &QShortcut::activated, this, &NodeFlowModule::onDeleteSelectedNode);

    // Wiring
    connect(paletteSearch_, &QLineEdit::textChanged, this, &NodeFlowModule::onFilterPalette);
    connect(paletteTree_, &QTreeWidget::itemDoubleClicked, this, &NodeFlowModule::onAddPaletteNode);
    connect(applyPropBtn, &QPushButton::clicked, this, &NodeFlowModule::onApplyNodeProps);
    connect(delNodeBtn, &QPushButton::clicked, this, &NodeFlowModule::onDeleteSelectedNode);
    connect(deleteBtn, &QToolButton::clicked, this, &NodeFlowModule::onDeleteSelectedNode);
    connect(exampleBtn, &QToolButton::clicked, engine_, &FlowEngine::loadExampleFlow);
    connect(clearBtn, &QToolButton::clicked, engine_, &FlowEngine::clear);
    connect(saveBtn, &QToolButton::clicked, this, &NodeFlowModule::onSaveFlow);
    connect(loadBtn, &QToolButton::clicked, this, &NodeFlowModule::onLoadFlow);
    connect(zoomInBtn, &QToolButton::clicked, this, [this]() { view_->scale(1.15, 1.15); });
    connect(zoomOutBtn, &QToolButton::clicked, this, [this]() { view_->scale(1.0 / 1.15, 1.0 / 1.15); });
    connect(zoomResetBtn, &QToolButton::clicked, this, [this]() { view_->resetTransform(); });

    connect(runBtn_, &QToolButton::toggled, this, [this](bool on) {
        engine_->setRunning(on);
        updateRunButtonVisual(on);
    });
    connect(editModeBtn_, &QToolButton::toggled, this, [this](bool on) {
        editMode_ = on;
        for (auto *item : nodeItems_) {
            item->setEditMode(editMode_);
        }
        statusLabel_->setText(QStringLiteral("%1  |  %2")
                                  .arg(engine_->isRunning() ? QStringLiteral("Flow Running") : QStringLiteral("Flow Stopped"),
                                       editMode_ ? QStringLiteral("Edit Mode: Drag corners to resize, click × to delete")
                                                 : QStringLiteral("Locked Layout")));
    });

    connect(engine_, &FlowEngine::graphChanged, this, &NodeFlowModule::rebuildScene);
    connect(engine_, &FlowEngine::valuesUpdated, this, &NodeFlowModule::updateNodeDisplays);

    engine_->loadExampleFlow();
    engine_->setRunning(true);
}

void NodeFlowModule::updateRunButtonVisual(bool running) {
    if (running) {
        runBtn_->setIcon(makeFlowIcon(QStringLiteral("<rect x='6' y='6' width='12' height='12' rx='1.5' fill='#f16a6a'/>"),
                                      QStringLiteral("#f16a6a")));
        runBtn_->setToolTip(QStringLiteral("Stop Flow Engine"));
    } else {
        runBtn_->setIcon(makeFlowIcon(QStringLiteral("<polygon points='6 4 20 12 6 20 6 4' fill='#4ec9b0'/>"),
                                      QStringLiteral("#4ec9b0")));
        runBtn_->setToolTip(QStringLiteral("Start Flow Engine"));
    }
    if (statusLabel_) {
        statusLabel_->setText(QStringLiteral("%1  |  %2")
                                  .arg(running ? QStringLiteral("Flow Running") : QStringLiteral("Flow Stopped"),
                                       editMode_ ? QStringLiteral("Edit Mode: Drag corners to resize, click × to delete")
                                                 : QStringLiteral("Locked Layout")));
        statusLabel_->setStyleSheet(running ? QStringLiteral("font-size: 8.5pt; color: #4ec9b0;")
                                            : QStringLiteral("font-size: 8.5pt; color: #d4a359;"));
    }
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

void NodeFlowModule::onFilterPalette(const QString &text) {
    const QString needle = text.trimmed();
    for (int i = 0; i < paletteTree_->topLevelItemCount(); ++i) {
        auto *grp = paletteTree_->topLevelItem(i);
        bool anyVisible = false;
        for (int j = 0; j < grp->childCount(); ++j) {
            auto *child = grp->child(j);
            const bool match = needle.isEmpty()
                               || child->text(0).contains(needle, Qt::CaseInsensitive)
                               || child->data(0, Qt::UserRole).toString().contains(needle, Qt::CaseInsensitive)
                               || grp->text(0).contains(needle, Qt::CaseInsensitive);
            child->setHidden(!match);
            if (match) anyVisible = true;
        }
        grp->setHidden(!anyVisible);
        if (anyVisible) grp->setExpanded(true);
    }
}

void NodeFlowModule::rebuildScene() {
    scene_->clear();
    nodeItems_.clear();
    edgeItems_.clear();

    // Subtle engineering grid lines
    QPen gridPen(QColor(0x28, 0x2b, 0x32), 1);
    for (int x = 0; x <= 1800; x += 28) scene_->addLine(x, 0, x, 1100, gridPen)->setZValue(-10);
    for (int y = 0; y <= 1100; y += 28) scene_->addLine(0, y, 1800, y, gridPen)->setZValue(-10);

    for (const auto &node : engine_->nodes()) {
        auto *item = new NodeCardItem(
            node,
            editMode_,
            [this](const QString &id, double nx, double ny) {
                if (auto *n = engine_->findNode(id)) {
                    n->x = nx;
                    n->y = ny;
                }
                rebuildWires();
            },
            [this](const QString &id, double nw, double nh) {
                if (auto *n = engine_->findNode(id)) {
                    n->width = nw;
                    n->height = nh;
                    if (id == selectedNodeId_) {
                        propWidthSpin_->blockSignals(true);
                        propHeightSpin_->blockSignals(true);
                        propWidthSpin_->setValue(static_cast<int>(nw));
                        propHeightSpin_->setValue(static_cast<int>(nh));
                        propWidthSpin_->blockSignals(false);
                        propHeightSpin_->blockSignals(false);
                    }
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
            },
            [this](const QString &id) {
                if (selectedNodeId_ == id) selectedNodeId_.clear();
                engine_->removeNode(id);
            });
        scene_->addItem(item);
        nodeItems_.insert(node.id, item);
    }

    rebuildWires();
    onActivated();
}

void NodeFlowModule::onActivated() {
    if (!view_) return;
    QTimer::singleShot(0, view_, [this]() {
        if (!view_) return;
        view_->horizontalScrollBar()->setValue(0);
        view_->verticalScrollBar()->setValue(0);
    });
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
        const double dx = std::max(46.0, std::abs(p2.x() - p1.x()) * 0.5);

        QPainterPath path(p1);
        path.cubicTo(QPointF(p1.x() + dx, p1.y()), QPointF(p2.x() - dx, p2.y()), p2);

        auto *wire = scene_->addPath(path, QPen(QColor(0x4f, 0xc1, 0xff), 2.0));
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

void NodeFlowModule::onAddPaletteNode(QTreeWidgetItem *item, int) {
    if (!item || !item->parent()) return; // Ignore category headers
    const QString type = item->data(0, Qt::UserRole).toString();
    if (type.isEmpty()) return;
    const int offset = (engine_->nodes().size() % 10) * 28;
    engine_->addNode(type, 80 + offset, 90 + offset);
}

void NodeFlowModule::onNodeSelected(const QString &nodeId) {
    selectedNodeId_ = nodeId;
    FlowNode *n = engine_->findNode(nodeId);
    if (!n) return;

    const auto info = FlowEngine::infoForType(n->type);
    inspectorHeader_->setText(QStringLiteral("%1 (%2 · %3)").arg(n->id, info.label, info.category));
    propTitleEdit_->setText(n->title);
    propWidthSpin_->setValue(static_cast<int>(n->width));
    propHeightSpin_->setValue(static_cast<int>(n->height));

    if (!info.primaryKey.isEmpty() && info.primaryKey != QStringLiteral("code")) {
        propPrimaryLabel_->setText(info.primaryLabel);
        propPrimaryEdit_->setText(n->params.value(info.primaryKey).toString());
        propPrimaryEdit_->setEnabled(true);
    } else {
        propPrimaryLabel_->setText(QStringLiteral("Param 1:"));
        propPrimaryEdit_->clear();
        propPrimaryEdit_->setEnabled(false);
    }

    if (!info.secondaryKey.isEmpty()) {
        propSecondaryLabel_->setText(info.secondaryLabel);
        propSecondaryEdit_->setText(n->params.value(info.secondaryKey).toString());
        propSecondaryEdit_->setEnabled(true);
    } else {
        propSecondaryLabel_->setText(QStringLiteral("Param 2:"));
        propSecondaryEdit_->clear();
        propSecondaryEdit_->setEnabled(false);
    }

    propScriptEdit_->setPlainText(n->params.value(QStringLiteral("code")).toString());
    propScriptEdit_->setEnabled(n->type == QStringLiteral("JsScript"));
}

void NodeFlowModule::onApplyNodeProps() {
    FlowNode *n = engine_->findNode(selectedNodeId_);
    if (!n) return;
    const auto info = FlowEngine::infoForType(n->type);
    n->title = propTitleEdit_->text().trimmed();
    n->width = propWidthSpin_->value();
    n->height = propHeightSpin_->value();

    auto setSmartParam = [](QVariantMap &params, const QString &key, const QString &raw) {
        bool ok = false;
        const double num = raw.toDouble(&ok);
        if (ok && !raw.contains(',') && !raw.contains(';')) {
            params[key] = num;
        } else {
            params[key] = raw;
        }
    };

    if (!info.primaryKey.isEmpty() && info.primaryKey != QStringLiteral("code")) {
        setSmartParam(n->params, info.primaryKey, propPrimaryEdit_->text().trimmed());
    }
    if (!info.secondaryKey.isEmpty()) {
        setSmartParam(n->params, info.secondaryKey, propSecondaryEdit_->text().trimmed());
    }
    if (n->type == QStringLiteral("JsScript")) {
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
