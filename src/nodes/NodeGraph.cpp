#include "nodes/NodeGraph.h"

#include <QJsonArray>
#include <QSet>
#include <cmath>
#include <numbers>

namespace emb {

FlowEngine::FlowEngine(DataBus *dataBus,
                       TransportManager *transportMgr,
                       MqttClient *mqttClient,
                       QObject *parent)
    : QObject(parent), dataBus_(dataBus), transportMgr_(transportMgr), mqttClient_(mqttClient) {
    tickTimer_ = new QTimer(this);
    tickTimer_->setInterval(50); // 20 Hz flow tick
    connect(tickTimer_, &QTimer::timeout, this, [this]() { step(-1.0); });
}

QString FlowEngine::defaultTitleForType(const QString &type) {
    if (type == QStringLiteral("DataBusIn")) return QStringLiteral("DataBus In");
    if (type == QStringLiteral("SignalGen")) return QStringLiteral("Signal Gen");
    if (type == QStringLiteral("GainOffset")) return QStringLiteral("Gain / Offset");
    if (type == QStringLiteral("LowpassIir")) return QStringLiteral("LPF Smooth");
    if (type == QStringLiteral("Threshold")) return QStringLiteral("Threshold");
    if (type == QStringLiteral("JsScript")) return QStringLiteral("JS Function");
    if (type == QStringLiteral("DataBusOut")) return QStringLiteral("DataBus Out");
    if (type == QStringLiteral("TransportTx")) return QStringLiteral("Transport TX");
    if (type == QStringLiteral("MqttPub")) return QStringLiteral("MQTT Publish");
    if (type == QStringLiteral("DebugProbe")) return QStringLiteral("Debug Probe");
    return type;
}

QVariantMap FlowEngine::defaultParamsForType(const QString &type) {
    QVariantMap p;
    if (type == QStringLiteral("DataBusIn")) {
        p[QStringLiteral("channel")] = QStringLiteral("sim://mcu/adc_raw");
    } else if (type == QStringLiteral("SignalGen")) {
        p[QStringLiteral("freqHz")] = 1.0;
        p[QStringLiteral("amplitude")] = 1.0;
        p[QStringLiteral("wave")] = QStringLiteral("sine");
    } else if (type == QStringLiteral("GainOffset")) {
        p[QStringLiteral("gain")] = 1.0;
        p[QStringLiteral("offset")] = 0.0;
    } else if (type == QStringLiteral("LowpassIir")) {
        p[QStringLiteral("alpha")] = 0.2;
    } else if (type == QStringLiteral("Threshold")) {
        p[QStringLiteral("threshold")] = 0.5;
    } else if (type == QStringLiteral("JsScript")) {
        p[QStringLiteral("code")] = QStringLiteral("return Math.abs(x) * 2.0;");
    } else if (type == QStringLiteral("DataBusOut")) {
        p[QStringLiteral("channel")] = QStringLiteral("flow://output_0");
    } else if (type == QStringLiteral("TransportTx")) {
        p[QStringLiteral("sessionId")] = QString();
        p[QStringLiteral("template")] = QStringLiteral("VAL={{value}}\n");
    } else if (type == QStringLiteral("MqttPub")) {
        p[QStringLiteral("topic")] = QStringLiteral("workbench/flow/out");
    }
    return p;
}

QString FlowEngine::addNode(const QString &type, double x, double y, const QVariantMap &params) {
    FlowNode n;
    n.id = QStringLiteral("n%1").arg(nextId_++);
    n.type = type;
    n.title = defaultTitleForType(type);
    n.x = x;
    n.y = y;
    n.params = defaultParamsForType(type);
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        n.params.insert(it.key(), it.value());
    }
    n.hasInputPort = !(type == QStringLiteral("DataBusIn") || type == QStringLiteral("SignalGen"));
    n.hasOutputPort = !(type == QStringLiteral("DataBusOut") || type == QStringLiteral("TransportTx")
                        || type == QStringLiteral("MqttPub") || type == QStringLiteral("DebugProbe"));
    nodes_.push_back(n);
    emit graphChanged();
    return n.id;
}

bool FlowEngine::removeNode(const QString &nodeId) {
    bool removed = false;
    for (int i = nodes_.size() - 1; i >= 0; --i) {
        if (nodes_[i].id == nodeId) {
            nodes_.removeAt(i);
            removed = true;
        }
    }
    if (!removed) return false;
    for (int i = edges_.size() - 1; i >= 0; --i) {
        if (edges_[i].fromNodeId == nodeId || edges_[i].toNodeId == nodeId) {
            edges_.removeAt(i);
        }
    }
    emit graphChanged();
    return true;
}

QString FlowEngine::addEdge(const QString &fromNodeId, const QString &toNodeId) {
    if (fromNodeId == toNodeId) return {};
    for (const auto &e : edges_) {
        if (e.fromNodeId == fromNodeId && e.toNodeId == toNodeId) return e.id;
    }
    FlowEdge e;
    e.id = QStringLiteral("e%1").arg(nextId_++);
    e.fromNodeId = fromNodeId;
    e.toNodeId = toNodeId;
    edges_.push_back(e);
    emit graphChanged();
    return e.id;
}

bool FlowEngine::removeEdge(const QString &edgeId) {
    for (int i = 0; i < edges_.size(); ++i) {
        if (edges_[i].id == edgeId) {
            edges_.removeAt(i);
            emit graphChanged();
            return true;
        }
    }
    return false;
}

void FlowEngine::clear() {
    nodes_.clear();
    edges_.clear();
    lpfState_.clear();
    lastTxValue_.clear();
    emit graphChanged();
}

FlowNode *FlowEngine::findNode(const QString &nodeId) {
    for (auto &n : nodes_) {
        if (n.id == nodeId) return &n;
    }
    return nullptr;
}

void FlowEngine::setRunning(bool running) {
    if (running) tickTimer_->start();
    else tickTimer_->stop();
}

void FlowEngine::step(double simTimeSec) {
    if (nodes_.isEmpty()) return;
    const double t = (simTimeSec >= 0.0) ? simTimeSec : (dataBus_ ? dataBus_->elapsedSeconds() : 0.0);

    // Topological ordering via Kahn's algorithm so multi-hop graphs evaluate in one pass
    QHash<QString, int> inDegree;
    QHash<QString, QStringList> adj;
    QHash<QString, QStringList> incoming;
    for (const auto &n : nodes_) inDegree.insert(n.id, 0);
    for (const auto &e : edges_) {
        adj[e.fromNodeId].append(e.toNodeId);
        incoming[e.toNodeId].append(e.fromNodeId);
        inDegree[e.toNodeId] = inDegree.value(e.toNodeId) + 1;
    }

    QStringList queue;
    for (const auto &n : nodes_) {
        if (inDegree.value(n.id) == 0) queue.append(n.id);
    }

    QStringList order;
    while (!queue.isEmpty()) {
        const QString u = queue.takeFirst();
        order.append(u);
        for (const QString &v : adj.value(u)) {
            inDegree[v] -= 1;
            if (inDegree[v] == 0) queue.append(v);
        }
    }
    // Append any nodes in cycles so they still evaluate gracefully
    QSet<QString> visited(order.begin(), order.end());
    for (const auto &n : nodes_) {
        if (!visited.contains(n.id)) order.append(n.id);
    }

    QHash<QString, double> values;
    for (const QString &nid : order) {
        FlowNode *node = findNode(nid);
        if (!node) continue;

        double inVal = 0.0;
        const auto &preds = incoming.value(nid);
        if (!preds.isEmpty()) {
            double sum = 0.0;
            for (const QString &p : preds) sum += values.value(p, 0.0);
            inVal = sum / static_cast<double>(preds.size());
        }

        double outVal = inVal;
        if (node->type == QStringLiteral("DataBusIn")) {
            const QString ch = node->params.value(QStringLiteral("channel")).toString();
            outVal = (dataBus_ && dataBus_->hasChannel(ch)) ? dataBus_->channelStats(ch).latestValue : 0.0;
            node->lastDisplay = QStringLiteral("%1 -> %2").arg(ch.section('/', -1)).arg(outVal, 0, 'f', 3);
        } else if (node->type == QStringLiteral("SignalGen")) {
            const double f = node->params.value(QStringLiteral("freqHz"), 1.0).toDouble();
            const double amp = node->params.value(QStringLiteral("amplitude"), 1.0).toDouble();
            const QString wave = node->params.value(QStringLiteral("wave"), QStringLiteral("sine")).toString();
            const double s = std::sin(2.0 * std::numbers::pi * f * t);
            outVal = (wave == QStringLiteral("square")) ? (s >= 0.0 ? amp : -amp) : (amp * s);
            node->lastDisplay = QStringLiteral("%1 Hz: %2").arg(f, 0, 'f', 1).arg(outVal, 0, 'f', 3);
        } else if (node->type == QStringLiteral("GainOffset")) {
            const double g = node->params.value(QStringLiteral("gain"), 1.0).toDouble();
            const double o = node->params.value(QStringLiteral("offset"), 0.0).toDouble();
            outVal = inVal * g + o;
            node->lastDisplay = QStringLiteral("y = %1").arg(outVal, 0, 'f', 3);
        } else if (node->type == QStringLiteral("LowpassIir")) {
            const double alpha = qBound(0.01, node->params.value(QStringLiteral("alpha"), 0.2).toDouble(), 1.0);
            const double prev = lpfState_.value(nid, inVal);
            outVal = prev + alpha * (inVal - prev);
            lpfState_.insert(nid, outVal);
            node->lastDisplay = QStringLiteral("LPF: %1").arg(outVal, 0, 'f', 3);
        } else if (node->type == QStringLiteral("Threshold")) {
            const double th = node->params.value(QStringLiteral("threshold"), 0.5).toDouble();
            outVal = (inVal >= th) ? 1.0 : 0.0;
            node->lastDisplay = outVal > 0.5 ? QStringLiteral("HIGH (1)") : QStringLiteral("LOW (0)");
        } else if (node->type == QStringLiteral("JsScript")) {
            const QString body = node->params.value(QStringLiteral("code")).toString();
            const QString fnSrc = QStringLiteral("(function(x, t) { %1 })").arg(body);
            QJSValue fn = jsEngine_.evaluate(fnSrc);
            if (fn.isCallable()) {
                QJSValue res = fn.call({QJSValue(inVal), QJSValue(t)});
                if (!res.isError()) {
                    outVal = res.toNumber();
                    node->lastDisplay = QStringLiteral("JS: %1").arg(outVal, 0, 'f', 3);
                } else {
                    node->lastDisplay = QStringLiteral("JS Err");
                }
            }
        } else if (node->type == QStringLiteral("DataBusOut")) {
            const QString ch = node->params.value(QStringLiteral("channel"), QStringLiteral("flow://out")).toString();
            if (dataBus_ && !ch.isEmpty()) {
                dataBus_->publishSample(ch, t, inVal);
            }
            node->lastDisplay = QStringLiteral("%1 = %2").arg(ch.section('/', -1)).arg(inVal, 0, 'f', 3);
        } else if (node->type == QStringLiteral("TransportTx")) {
            const QString sid = node->params.value(QStringLiteral("sessionId")).toString();
            QString tpl = node->params.value(QStringLiteral("template"), QStringLiteral("VAL={{value}}\n")).toString();
            tpl.replace(QStringLiteral("{{value}}"), QString::number(inVal, 'f', 4));
            if (transportMgr_ && !sid.isEmpty() && std::abs(inVal - lastTxValue_.value(nid, -1e9)) > 1e-4) {
                transportMgr_->sendToTransport(sid, tpl.toUtf8());
                lastTxValue_.insert(nid, inVal);
            }
            node->lastDisplay = QStringLiteral("TX: %1").arg(inVal, 0, 'f', 3);
        } else if (node->type == QStringLiteral("MqttPub")) {
            const QString topic = node->params.value(QStringLiteral("topic")).toString();
            if (mqttClient_ && mqttClient_->isConnected() && !topic.isEmpty()) {
                mqttClient_->publish(topic, QByteArray::number(inVal, 'f', 4));
            }
            node->lastDisplay = QStringLiteral("PUB: %1").arg(inVal, 0, 'f', 3);
        } else if (node->type == QStringLiteral("DebugProbe")) {
            node->lastDisplay = QStringLiteral("VAL = %1").arg(inVal, 0, 'f', 4);
        }

        node->lastValue = outVal;
        values.insert(nid, outVal);
    }

    emit valuesUpdated();
}

void FlowEngine::loadExampleFlow() {
    clear();
    const QString nGen = addNode(QStringLiteral("SignalGen"), 40, 80,
                                 {{QStringLiteral("freqHz"), 0.8}, {QStringLiteral("amplitude"), 1.5}});
    const QString nLpf = addNode(QStringLiteral("LowpassIir"), 260, 50,
                                 {{QStringLiteral("alpha"), 0.25}});
    const QString nJs = addNode(QStringLiteral("JsScript"), 260, 190,
                                {{QStringLiteral("code"), QStringLiteral("return x * x * 0.5;")}});
    const QString nTh = addNode(QStringLiteral("Threshold"), 500, 190,
                                {{QStringLiteral("threshold"), 0.6}});
    const QString nOut = addNode(QStringLiteral("DataBusOut"), 500, 50,
                                 {{QStringLiteral("channel"), QStringLiteral("flow://smoothed_signal")}});
    const QString nDbg = addNode(QStringLiteral("DebugProbe"), 730, 190);

    addEdge(nGen, nLpf);
    addEdge(nGen, nJs);
    addEdge(nLpf, nOut);
    addEdge(nJs, nTh);
    addEdge(nTh, nDbg);
}

QJsonObject FlowEngine::toJson() const {
    QJsonArray nArr;
    for (const auto &n : nodes_) {
        QJsonObject o;
        o[QStringLiteral("id")] = n.id;
        o[QStringLiteral("type")] = n.type;
        o[QStringLiteral("title")] = n.title;
        o[QStringLiteral("x")] = n.x;
        o[QStringLiteral("y")] = n.y;
        o[QStringLiteral("params")] = QJsonObject::fromVariantMap(n.params);
        nArr.append(o);
    }
    QJsonArray eArr;
    for (const auto &e : edges_) {
        QJsonObject o;
        o[QStringLiteral("id")] = e.id;
        o[QStringLiteral("from")] = e.fromNodeId;
        o[QStringLiteral("to")] = e.toNodeId;
        eArr.append(o);
    }
    QJsonObject root;
    root[QStringLiteral("nodes")] = nArr;
    root[QStringLiteral("edges")] = eArr;
    return root;
}

void FlowEngine::fromJson(const QJsonObject &obj) {
    clear();
    const QJsonArray nArr = obj.value(QStringLiteral("nodes")).toArray();
    for (const auto &v : nArr) {
        const QJsonObject o = v.toObject();
        FlowNode n;
        n.id = o.value(QStringLiteral("id")).toString();
        n.type = o.value(QStringLiteral("type")).toString();
        n.title = o.value(QStringLiteral("title")).toString(defaultTitleForType(n.type));
        n.x = o.value(QStringLiteral("x")).toDouble();
        n.y = o.value(QStringLiteral("y")).toDouble();
        n.params = o.value(QStringLiteral("params")).toObject().toVariantMap();
        n.hasInputPort = !(n.type == QStringLiteral("DataBusIn") || n.type == QStringLiteral("SignalGen"));
        n.hasOutputPort = !(n.type == QStringLiteral("DataBusOut") || n.type == QStringLiteral("TransportTx")
                            || n.type == QStringLiteral("MqttPub") || n.type == QStringLiteral("DebugProbe"));
        nodes_.push_back(n);
    }
    const QJsonArray eArr = obj.value(QStringLiteral("edges")).toArray();
    for (const auto &v : eArr) {
        const QJsonObject o = v.toObject();
        edges_.push_back(FlowEdge{o.value(QStringLiteral("id")).toString(),
                                  o.value(QStringLiteral("from")).toString(),
                                  o.value(QStringLiteral("to")).toString()});
    }
    emit graphChanged();
}

} // namespace emb
