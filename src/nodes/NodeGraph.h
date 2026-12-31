#pragma once

#include "core/DataBus.h"
#include "transports/MqttClient.h"
#include "transports/TransportManager.h"

#include <QHash>
#include <QJSEngine>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>
#include <deque>
#include <vector>

namespace emb {

struct NodeTypeInfo {
    QString type;
    QString category; // Common, Network & I/O, Function & Logic, Parser & Data, Math & Matrix (Eigen), Signal Processing (DSP)
    QString label;
    QString accentHex;
    bool hasInput = true;
    bool hasOutput = true;
    QString primaryKey;
    QString primaryLabel;
    QString secondaryKey;
    QString secondaryLabel;
};

struct FlowNode {
    QString id;
    QString type;
    QString title;
    double x = 0.0;
    double y = 0.0;
    double width = 178.0;
    double height = 78.0;
    QVariantMap params;
    double lastValue = 0.0;
    QString lastDisplay;
    bool hasInputPort = true;
    bool hasOutputPort = true;
};

struct FlowEdge {
    QString id;
    QString fromNodeId;
    QString toNodeId;
};

/**
 * Real-time dataflow execution engine supporting full Node-RED-style node groups,
 * Serial/TCP/UDP/MQTT I/O, QJSEngine scripting, Eigen 3.4 Linear Algebra & Matrix nodes,
 * and DSP blocks (FIR, IIR, FFT Peak, Envelope, Derivative, Moving Average).
 */
class FlowEngine : public QObject {
    Q_OBJECT

public:
    explicit FlowEngine(DataBus *dataBus,
                        TransportManager *transportMgr,
                        MqttClient *mqttClient = nullptr,
                        QObject *parent = nullptr);

    static const QList<NodeTypeInfo> &nodeCatalog();
    static NodeTypeInfo infoForType(const QString &type);

    QString addNode(const QString &type, double x, double y, const QVariantMap &params = {});
    bool removeNode(const QString &nodeId);
    QString addEdge(const QString &fromNodeId, const QString &toNodeId);
    bool removeEdge(const QString &edgeId);
    void clear();

    FlowNode *findNode(const QString &nodeId);
    const QList<FlowNode> &nodes() const { return nodes_; }
    const QList<FlowEdge> &edges() const { return edges_; }

    void setRunning(bool running);
    bool isRunning() const { return tickTimer_->isActive(); }

    // Execute one deterministic evaluation step (also called directly in unit tests)
    void step(double simTimeSec = -1.0);

    void loadExampleFlow();
    QJsonObject toJson() const;
    void fromJson(const QJsonObject &obj);

signals:
    void graphChanged();
    void valuesUpdated();

private:
    static QString defaultTitleForType(const QString &type);
    static QVariantMap defaultParamsForType(const QString &type);

    DataBus *dataBus_;
    TransportManager *transportMgr_;
    MqttClient *mqttClient_;
    QJSEngine jsEngine_;

    QList<FlowNode> nodes_;
    QList<FlowEdge> edges_;
    QHash<QString, double> lpfState_;
    QHash<QString, double> lastTxValue_;
    QHash<QString, double> rbeState_;
    QHash<QString, double> rateState_;
    QHash<QString, double> prevDerivX_;
    QHash<QString, double> prevDerivT_;
    QHash<QString, double> integState_;
    QHash<QString, double> envState_;
    QHash<QString, std::deque<double>> ringHistory_;
    QHash<QString, double> linkBus_;
    int nextId_ = 1;
    QTimer *tickTimer_ = nullptr;
};

} // namespace emb
