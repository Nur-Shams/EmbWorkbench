#pragma once

#include "core/ModuleInterface.h"
#include "nodes/NodeGraph.h"

#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QObject>
#include <QPlainTextEdit>
#include <QPushButton>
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
    QString tooltip() const override { return QStringLiteral("Node-RED Style Visual Flow Editor for Serial, TCP, UDP, MQTT & JS Scripts"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

    FlowEngine *engine() const { return engine_; }

private slots:
    void rebuildScene();
    void updateNodeDisplays();
    void onAddPaletteNode(QListWidgetItem *item);
    void onNodeSelected(const QString &nodeId);
    void onApplyNodeProps();
    void onDeleteSelectedNode();
    void onSaveFlow();
    void onLoadFlow();

private:
    void rebuildWires();

    FlowEngine *engine_ = nullptr;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    QListWidget *paletteList_ = nullptr;
    QLabel *inspectorHeader_ = nullptr;
    QLineEdit *propTitleEdit_ = nullptr;
    QLineEdit *propPrimaryEdit_ = nullptr;
    QLabel *propPrimaryLabel_ = nullptr;
    QPlainTextEdit *propScriptEdit_ = nullptr;
    QPushButton *runBtn_ = nullptr;

    QGraphicsScene *scene_ = nullptr;
    QGraphicsView *view_ = nullptr;
    QHash<QString, NodeCardItem *> nodeItems_;
    QList<QGraphicsPathItem *> edgeItems_;
    QString selectedNodeId_;
    QString pendingWireSourceId_;
};

} // namespace emb
