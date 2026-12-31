#pragma once

#include "core/ModuleInterface.h"
#include "nodes/NodeGraph.h"

#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QWidget>

namespace emb {

class NodeCardItem;

class NodeFlowModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit NodeFlowModule(DataBus *dataBus,
                            TransportManager *transportMgr,
                            MqttClient *mqttClient,
                            QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("node_flow"); }
    QString title() const override { return QStringLiteral("Node Flow Editor"); }
    QString tooltip() const override { return QStringLiteral("Node-RED Style Visual Flow Editor with Eigen Matrix & DSP Nodes"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }
    void onActivated() override;

    FlowEngine *engine() const { return engine_; }

private slots:
    void rebuildScene();
    void updateNodeDisplays();
    void onAddPaletteNode(QTreeWidgetItem *item, int column);
    void onFilterPalette(const QString &text);
    void onNodeSelected(const QString &nodeId);
    void onApplyNodeProps();
    void onDeleteSelectedNode();
    void onSaveFlow();
    void onLoadFlow();

private:
    void rebuildWires();
    void updateRunButtonVisual(bool running);

    FlowEngine *engine_ = nullptr;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    QLineEdit *paletteSearch_ = nullptr;
    QTreeWidget *paletteTree_ = nullptr;
    QLabel *inspectorHeader_ = nullptr;
    QLineEdit *propTitleEdit_ = nullptr;
    QSpinBox *propWidthSpin_ = nullptr;
    QSpinBox *propHeightSpin_ = nullptr;
    QLabel *propPrimaryLabel_ = nullptr;
    QLineEdit *propPrimaryEdit_ = nullptr;
    QLabel *propSecondaryLabel_ = nullptr;
    QLineEdit *propSecondaryEdit_ = nullptr;
    QPlainTextEdit *propScriptEdit_ = nullptr;

    QToolButton *runBtn_ = nullptr;
    QToolButton *editModeBtn_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    bool editMode_ = true;

    QGraphicsScene *scene_ = nullptr;
    QGraphicsView *view_ = nullptr;
    QHash<QString, NodeCardItem *> nodeItems_;
    QList<QGraphicsPathItem *> edgeItems_;
    QString selectedNodeId_;
    QString pendingWireSourceId_;
};

} // namespace emb
