#include "nodes/NodeGraph.h"

#include "dsp/FftEngine.h"
#include "dsp/FilterDesign.h"

#include <Eigen/Dense>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace emb {

namespace {
// Parse semicolon-separated rows of comma-separated doubles into Eigen::MatrixXd
// e.g. "1,0;0,1" or "2,-1;1,3"
Eigen::MatrixXd parseMatrix(const QString &text, int fallbackRows = 2, int fallbackCols = 2) {
    const QStringList rows = text.split(';', Qt::SkipEmptyParts);
    if (rows.isEmpty()) {
        return Eigen::MatrixXd::Identity(fallbackRows, fallbackCols);
    }
    std::vector<std::vector<double>> parsed;
    std::size_t cols = 0;
    for (const QString &r : rows) {
        const QStringList parts = r.split(',', Qt::SkipEmptyParts);
        std::vector<double> vals;
        for (const QString &tok : parts) {
            bool ok = false;
            const double v = tok.trimmed().toDouble(&ok);
            vals.push_back(ok ? v : 0.0);
        }
        if (!vals.empty()) {
            cols = std::max(cols, vals.size());
            parsed.push_back(std::move(vals));
        }
    }
    if (parsed.empty() || cols == 0) {
        return Eigen::MatrixXd::Identity(fallbackRows, fallbackCols);
    }
    Eigen::MatrixXd M = Eigen::MatrixXd::Zero(static_cast<Eigen::Index>(parsed.size()),
                                              static_cast<Eigen::Index>(cols));
    for (std::size_t i = 0; i < parsed.size(); ++i) {
        for (std::size_t j = 0; j < parsed[i].size(); ++j) {
            M(static_cast<Eigen::Index>(i), static_cast<Eigen::Index>(j)) = parsed[i][j];
        }
    }
    return M;
}

Eigen::VectorXd parseVector(const QString &text) {
    const QStringList parts = text.split(',', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        Eigen::VectorXd v(1);
        v(0) = 0.0;
        return v;
    }
    Eigen::VectorXd v(parts.size());
    for (int i = 0; i < parts.size(); ++i) {
        bool ok = false;
        const double val = parts[i].trimmed().toDouble(&ok);
        v(i) = ok ? val : 0.0;
    }
    return v;
}

QString formatVecShort(const Eigen::VectorXd &v) {
    QStringList parts;
    const Eigen::Index lim = std::min<Eigen::Index>(v.size(), 4);
    for (Eigen::Index i = 0; i < lim; ++i) {
        parts << QString::number(v(i), 'f', 2);
    }
    if (v.size() > 4) parts << QStringLiteral("..");
    return QStringLiteral("[%1]").arg(parts.join(','));
}
} // namespace

const QList<NodeTypeInfo> &FlowEngine::nodeCatalog() {
    static const QList<NodeTypeInfo> catalog = {
        // ---- Common (Node-RED core) ----
        {QStringLiteral("Inject"), QStringLiteral("Common"), QStringLiteral("Inject"), QStringLiteral("#4c78a8"), false, true, QStringLiteral("payload"), QStringLiteral("Payload:"), QStringLiteral("stepInc"), QStringLiteral("Step Inc:")},
        {QStringLiteral("DebugProbe"), QStringLiteral("Common"), QStringLiteral("Debug"), QStringLiteral("#3c8c6c"), true, false, QStringLiteral("prefix"), QStringLiteral("Label:"), {}, {}},
        {QStringLiteral("Comment"), QStringLiteral("Common"), QStringLiteral("Comment"), QStringLiteral("#5c6370"), false, false, QStringLiteral("note"), QStringLiteral("Note:"), {}, {}},
        {QStringLiteral("LinkIn"), QStringLiteral("Common"), QStringLiteral("Link In"), QStringLiteral("#5a769a"), false, true, QStringLiteral("linkName"), QStringLiteral("Link Bus:"), {}, {}},
        {QStringLiteral("LinkOut"), QStringLiteral("Common"), QStringLiteral("Link Out"), QStringLiteral("#5a769a"), true, false, QStringLiteral("linkName"), QStringLiteral("Link Bus:"), {}, {}},

        // ---- Network & I/O ----
        {QStringLiteral("DataBusIn"), QStringLiteral("Network & I/O"), QStringLiteral("DataBus In"), QStringLiteral("#0e639c"), false, true, QStringLiteral("channel"), QStringLiteral("Channel URI:"), {}, {}},
        {QStringLiteral("DataBusOut"), QStringLiteral("Network & I/O"), QStringLiteral("DataBus Out"), QStringLiteral("#1f7a64"), true, false, QStringLiteral("channel"), QStringLiteral("Channel URI:"), {}, {}},
        {QStringLiteral("SerialIn"), QStringLiteral("Network & I/O"), QStringLiteral("Serial In"), QStringLiteral("#166aa3"), false, true, QStringLiteral("channel"), QStringLiteral("Serial Ch:"), {}, {}},
        {QStringLiteral("SerialOut"), QStringLiteral("Network & I/O"), QStringLiteral("Serial Out"), QStringLiteral("#1f7a64"), true, false, QStringLiteral("sessionId"), QStringLiteral("Session ID:"), QStringLiteral("template"), QStringLiteral("TX Format:")},
        {QStringLiteral("TcpIn"), QStringLiteral("Network & I/O"), QStringLiteral("TCP In"), QStringLiteral("#166aa3"), false, true, QStringLiteral("channel"), QStringLiteral("TCP Ch:"), {}, {}},
        {QStringLiteral("TcpOut"), QStringLiteral("Network & I/O"), QStringLiteral("TCP Out"), QStringLiteral("#1f7a64"), true, false, QStringLiteral("sessionId"), QStringLiteral("Session ID:"), QStringLiteral("template"), QStringLiteral("TX Format:")},
        {QStringLiteral("UdpIn"), QStringLiteral("Network & I/O"), QStringLiteral("UDP In"), QStringLiteral("#166aa3"), false, true, QStringLiteral("channel"), QStringLiteral("UDP Ch:"), {}, {}},
        {QStringLiteral("UdpOut"), QStringLiteral("Network & I/O"), QStringLiteral("UDP Out"), QStringLiteral("#1f7a64"), true, false, QStringLiteral("sessionId"), QStringLiteral("Session ID:"), QStringLiteral("template"), QStringLiteral("TX Format:")},
        {QStringLiteral("MqttIn"), QStringLiteral("Network & I/O"), QStringLiteral("MQTT In"), QStringLiteral("#207898"), false, true, QStringLiteral("topic"), QStringLiteral("Topic / Ch:"), {}, {}},
        {QStringLiteral("MqttPub"), QStringLiteral("Network & I/O"), QStringLiteral("MQTT Out"), QStringLiteral("#1f7a64"), true, false, QStringLiteral("topic"), QStringLiteral("MQTT Topic:"), {}, {}},
        {QStringLiteral("TransportTx"), QStringLiteral("Network & I/O"), QStringLiteral("Transport TX"), QStringLiteral("#1f7a64"), true, false, QStringLiteral("sessionId"), QStringLiteral("Session ID:"), QStringLiteral("template"), QStringLiteral("Template:")},

        // ---- Function & Logic ----
        {QStringLiteral("JsScript"), QStringLiteral("Function & Logic"), QStringLiteral("Function (JS)"), QStringLiteral("#a67016"), true, true, QStringLiteral("code"), QStringLiteral("JS Body:"), {}, {}},
        {QStringLiteral("Switch"), QStringLiteral("Function & Logic"), QStringLiteral("Switch"), QStringLiteral("#b57d24"), true, true, QStringLiteral("op"), QStringLiteral("Op (>,<,>=,==):"), QStringLiteral("threshold"), QStringLiteral("Compare To:")},
        {QStringLiteral("Change"), QStringLiteral("Function & Logic"), QStringLiteral("Change / Clamp"), QStringLiteral("#b57d24"), true, true, QStringLiteral("minVal"), QStringLiteral("Clamp Min:"), QStringLiteral("maxVal"), QStringLiteral("Clamp Max:")},
        {QStringLiteral("RangeMap"), QStringLiteral("Function & Logic"), QStringLiteral("Range Map"), QStringLiteral("#b57d24"), true, true, QStringLiteral("inRange"), QStringLiteral("In (lo,hi):"), QStringLiteral("outRange"), QStringLiteral("Out (lo,hi):")},
        {QStringLiteral("Template"), QStringLiteral("Function & Logic"), QStringLiteral("Template"), QStringLiteral("#b57d24"), true, true, QStringLiteral("template"), QStringLiteral("Template:"), {}, {}},
        {QStringLiteral("Delay"), QStringLiteral("Function & Logic"), QStringLiteral("Delay (z^-N)"), QStringLiteral("#9e6b28"), true, true, QStringLiteral("samples"), QStringLiteral("Samples N:"), {}, {}},
        {QStringLiteral("Threshold"), QStringLiteral("Function & Logic"), QStringLiteral("Threshold"), QStringLiteral("#b57d24"), true, true, QStringLiteral("threshold"), QStringLiteral("Threshold:"), {}, {}},
        {QStringLiteral("RateLimit"), QStringLiteral("Function & Logic"), QStringLiteral("Rate Limit"), QStringLiteral("#9e6b28"), true, true, QStringLiteral("maxDelta"), QStringLiteral("Max dX/tick:"), {}, {}},
        {QStringLiteral("RbeFilter"), QStringLiteral("Function & Logic"), QStringLiteral("Filter (RBE)"), QStringLiteral("#9e6b28"), true, true, QStringLiteral("deadband"), QStringLiteral("Deadband:"), {}, {}},

        // ---- Parser & Data ----
        {QStringLiteral("JsonParse"), QStringLiteral("Parser & Data"), QStringLiteral("JSON"), QStringLiteral("#8b6b3e"), true, true, QStringLiteral("key"), QStringLiteral("Field Key:"), {}, {}},
        {QStringLiteral("CsvParse"), QStringLiteral("Parser & Data"), QStringLiteral("CSV Column"), QStringLiteral("#8b6b3e"), true, true, QStringLiteral("column"), QStringLiteral("Col Index:"), {}, {}},
        {QStringLiteral("Split"), QStringLiteral("Parser & Data"), QStringLiteral("Split Vec"), QStringLiteral("#8b6b3e"), true, true, QStringLiteral("index"), QStringLiteral("Element Idx:"), {}, {}},
        {QStringLiteral("Join"), QStringLiteral("Parser & Data"), QStringLiteral("Join Vec"), QStringLiteral("#8b6b3e"), true, true, QStringLiteral("mode"), QStringLiteral("Reduce (vec/sum/mean):"), {}, {}},

        // ---- Advanced Math & Matrix (Eigen) ----
        {QStringLiteral("MathOp"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Math Op"), QStringLiteral("#8c3b8e"), true, true, QStringLiteral("op"), QStringLiteral("Op (add/mul/pow/sqrt/log10/abs):"), QStringLiteral("operand"), QStringLiteral("Param / B:")},
        {QStringLiteral("GainOffset"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Gain & Offset"), QStringLiteral("#8c3b8e"), true, true, QStringLiteral("gain"), QStringLiteral("Gain:"), QStringLiteral("offset"), QStringLiteral("Offset:")},
        {QStringLiteral("TrigOp"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Trig / Hyperbolic"), QStringLiteral("#8c3b8e"), true, true, QStringLiteral("func"), QStringLiteral("Func (sin/cos/tan/atan/deg2rad):"), {}, {}},
        {QStringLiteral("VecStats"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Vector Stats"), QStringLiteral("#8c3b8e"), true, true, QStringLiteral("metric"), QStringLiteral("Metric (rms/mean/std/max/l2):"), QStringLiteral("window"), QStringLiteral("Window N:")},
        {QStringLiteral("MatrixMul"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Matrix Multiply"), QStringLiteral("#7a3299"), true, true, QStringLiteral("matrix"), QStringLiteral("Matrix A (r;r):"), QStringLiteral("vector"), QStringLiteral("Vec x (or in):")},
        {QStringLiteral("MatrixInvTrans"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Matrix Inv / Eig / Det"), QStringLiteral("#7a3299"), true, true, QStringLiteral("op"), QStringLiteral("Op (det/trace/inv/transpose/eig):"), QStringLiteral("matrix"), QStringLiteral("Matrix A (r;r):")},
        {QStringLiteral("LinearTransform"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Linear Calib (Ax+b)"), QStringLiteral("#7a3299"), true, true, QStringLiteral("matrix"), QStringLiteral("Matrix A (r;r):"), QStringLiteral("bias"), QStringLiteral("Bias b (c,c):")},
        {QStringLiteral("VecNormDot"), QStringLiteral("Math & Matrix (Eigen)"), QStringLiteral("Dot / L2 Norm"), QStringLiteral("#7a3299"), true, true, QStringLiteral("op"), QStringLiteral("Op (dot/norm/cos):"), QStringLiteral("refVec"), QStringLiteral("Ref Vec:")},

        // ---- Signal Processing (DSP) ----
        {QStringLiteral("SignalGen"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("Signal Generator"), QStringLiteral("#2c6f9e"), false, true, QStringLiteral("freqHz"), QStringLiteral("Freq (Hz):"), QStringLiteral("wave"), QStringLiteral("Wave (sine/square/tri/noise):")},
        {QStringLiteral("FirFilter"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("FIR Filter"), QStringLiteral("#6c4a9b"), true, true, QStringLiteral("cutoffHz"), QStringLiteral("Cutoff (Hz):"), QStringLiteral("taps"), QStringLiteral("Taps:")},
        {QStringLiteral("LowpassIir"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("IIR Lowpass"), QStringLiteral("#6c4a9b"), true, true, QStringLiteral("alpha"), QStringLiteral("Alpha (0-1):"), {}, {}},
        {QStringLiteral("MovingAvg"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("Moving Average"), QStringLiteral("#6c4a9b"), true, true, QStringLiteral("window"), QStringLiteral("Window N:"), {}, {}},
        {QStringLiteral("FftPeak"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("FFT Peak Freq"), QStringLiteral("#6c4a9b"), true, true, QStringLiteral("sampleRateHz"), QStringLiteral("Sample Rate:"), QStringLiteral("window"), QStringLiteral("FFT Size:")},
        {QStringLiteral("EnvelopeAbs"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("Envelope Detector"), QStringLiteral("#6c4a9b"), true, true, QStringLiteral("release"), QStringLiteral("Release (0-1):"), {}, {}},
        {QStringLiteral("Derivative"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("Deriv / Integrator"), QStringLiteral("#6c4a9b"), true, true, QStringLiteral("mode"), QStringLiteral("Mode (diff/integrate):"), {}, {}},
        {QStringLiteral("NoiseGate"), QStringLiteral("Signal Processing (DSP)"), QStringLiteral("Noise Gate"), QStringLiteral("#6c4a9b"), true, true, QStringLiteral("floor"), QStringLiteral("Floor |x|:"), {}, {}},
    };
    return catalog;
}

NodeTypeInfo FlowEngine::infoForType(const QString &type) {
    for (const auto &info : nodeCatalog()) {
        if (info.type == type) return info;
    }
    NodeTypeInfo fallback;
    fallback.type = type;
    fallback.category = QStringLiteral("Common");
    fallback.label = type;
    fallback.accentHex = QStringLiteral("#0e639c");
    return fallback;
}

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
    return infoForType(type).label;
}

QVariantMap FlowEngine::defaultParamsForType(const QString &type) {
    QVariantMap p;
    if (type == QStringLiteral("Inject")) {
        p[QStringLiteral("payload")] = 1.0;
        p[QStringLiteral("stepInc")] = 0.0;
    } else if (type == QStringLiteral("Comment")) {
        p[QStringLiteral("note")] = QStringLiteral("Flow note...");
    } else if (type == QStringLiteral("LinkIn") || type == QStringLiteral("LinkOut")) {
        p[QStringLiteral("linkName")] = QStringLiteral("bus_a");
    } else if (type == QStringLiteral("DataBusIn") || type == QStringLiteral("SerialIn")
               || type == QStringLiteral("TcpIn") || type == QStringLiteral("UdpIn")) {
        p[QStringLiteral("channel")] = QStringLiteral("sim://mcu/adc_raw");
    } else if (type == QStringLiteral("MqttIn")) {
        p[QStringLiteral("topic")] = QStringLiteral("mqtt://sensors/temp");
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
    } else if (type == QStringLiteral("Switch")) {
        p[QStringLiteral("op")] = QStringLiteral(">");
        p[QStringLiteral("threshold")] = 0.0;
    } else if (type == QStringLiteral("Change")) {
        p[QStringLiteral("minVal")] = -10.0;
        p[QStringLiteral("maxVal")] = 10.0;
    } else if (type == QStringLiteral("RangeMap")) {
        p[QStringLiteral("inRange")] = QStringLiteral("-1,1");
        p[QStringLiteral("outRange")] = QStringLiteral("0,100");
    } else if (type == QStringLiteral("Template")) {
        p[QStringLiteral("template")] = QStringLiteral("val={{value}}");
    } else if (type == QStringLiteral("Delay")) {
        p[QStringLiteral("samples")] = 5;
    } else if (type == QStringLiteral("RateLimit")) {
        p[QStringLiteral("maxDelta")] = 0.15;
    } else if (type == QStringLiteral("RbeFilter")) {
        p[QStringLiteral("deadband")] = 0.05;
    } else if (type == QStringLiteral("JsonParse")) {
        p[QStringLiteral("key")] = QStringLiteral("value");
    } else if (type == QStringLiteral("CsvParse")) {
        p[QStringLiteral("column")] = 0;
    } else if (type == QStringLiteral("Split")) {
        p[QStringLiteral("index")] = 0;
    } else if (type == QStringLiteral("Join")) {
        p[QStringLiteral("mode")] = QStringLiteral("vec");
    } else if (type == QStringLiteral("MathOp")) {
        p[QStringLiteral("op")] = QStringLiteral("mul");
        p[QStringLiteral("operand")] = 2.0;
    } else if (type == QStringLiteral("TrigOp")) {
        p[QStringLiteral("func")] = QStringLiteral("sin");
    } else if (type == QStringLiteral("VecStats")) {
        p[QStringLiteral("metric")] = QStringLiteral("rms");
        p[QStringLiteral("window")] = 20;
    } else if (type == QStringLiteral("MatrixMul")) {
        p[QStringLiteral("matrix")] = QStringLiteral("2,0;0,3");
        p[QStringLiteral("vector")] = QStringLiteral("1,1");
    } else if (type == QStringLiteral("MatrixInvTrans")) {
        p[QStringLiteral("op")] = QStringLiteral("det");
        p[QStringLiteral("matrix")] = QStringLiteral("4,1;2,3");
    } else if (type == QStringLiteral("LinearTransform")) {
        p[QStringLiteral("matrix")] = QStringLiteral("1.05,0.02;0.01,0.98");
        p[QStringLiteral("bias")] = QStringLiteral("0.0,0.0");
    } else if (type == QStringLiteral("VecNormDot")) {
        p[QStringLiteral("op")] = QStringLiteral("dot");
        p[QStringLiteral("refVec")] = QStringLiteral("1,0.5");
    } else if (type == QStringLiteral("FirFilter")) {
        p[QStringLiteral("cutoffHz")] = 2.5;
        p[QStringLiteral("taps")] = 15;
        p[QStringLiteral("sampleRateHz")] = 20.0;
    } else if (type == QStringLiteral("MovingAvg")) {
        p[QStringLiteral("window")] = 8;
    } else if (type == QStringLiteral("FftPeak")) {
        p[QStringLiteral("sampleRateHz")] = 20.0;
        p[QStringLiteral("window")] = 64;
    } else if (type == QStringLiteral("EnvelopeAbs")) {
        p[QStringLiteral("release")] = 0.08;
    } else if (type == QStringLiteral("Derivative")) {
        p[QStringLiteral("mode")] = QStringLiteral("diff");
    } else if (type == QStringLiteral("NoiseGate")) {
        p[QStringLiteral("floor")] = 0.1;
    } else if (type == QStringLiteral("DataBusOut")) {
        p[QStringLiteral("channel")] = QStringLiteral("flow://output_0");
    } else if (type == QStringLiteral("TransportTx") || type == QStringLiteral("SerialOut")
               || type == QStringLiteral("TcpOut") || type == QStringLiteral("UdpOut")) {
        p[QStringLiteral("sessionId")] = QString();
        p[QStringLiteral("template")] = QStringLiteral("VAL={{value}}\n");
    } else if (type == QStringLiteral("MqttPub")) {
        p[QStringLiteral("topic")] = QStringLiteral("workbench/flow/out");
    }
    return p;
}

QString FlowEngine::addNode(const QString &type, double x, double y, const QVariantMap &params) {
    const auto info = infoForType(type);
    FlowNode n;
    n.id = QStringLiteral("n%1").arg(nextId_++);
    n.type = type;
    n.title = info.label;
    n.x = x;
    n.y = y;
    n.width = 178.0;
    n.height = (type == QStringLiteral("Comment")) ? 66.0 : 78.0;
    n.params = defaultParamsForType(type);
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        n.params.insert(it.key(), it.value());
    }
    n.hasInputPort = info.hasInput;
    n.hasOutputPort = info.hasOutput;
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
    rbeState_.clear();
    rateState_.clear();
    prevDerivX_.clear();
    prevDerivT_.clear();
    integState_.clear();
    envState_.clear();
    ringHistory_.clear();
    linkBus_.clear();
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

    // Topological ordering via Kahn's algorithm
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
    QSet<QString> visited(order.begin(), order.end());
    for (const auto &n : nodes_) {
        if (!visited.contains(n.id)) order.append(n.id);
    }

    QHash<QString, double> values;
    QHash<QString, Eigen::VectorXd> vecValues;

    for (const QString &nid : order) {
        FlowNode *node = findNode(nid);
        if (!node) continue;

        const auto &preds = incoming.value(nid);
        QList<double> inScalars;
        inScalars.reserve(preds.size());
        Eigen::VectorXd inVec;
        for (const QString &p : preds) {
            inScalars.append(values.value(p, 0.0));
        }
        if (preds.size() == 1 && vecValues.contains(preds.first())) {
            inVec = vecValues.value(preds.first());
        } else if (!inScalars.isEmpty()) {
            inVec.resize(inScalars.size());
            for (int i = 0; i < inScalars.size(); ++i) inVec(i) = inScalars[i];
        }

        double inVal = 0.0;
        if (!inScalars.isEmpty()) {
            double sum = 0.0;
            for (double v : inScalars) sum += v;
            inVal = sum / static_cast<double>(inScalars.size());
        }

        double outVal = inVal;
        Eigen::VectorXd outVec;
        bool hasOutVec = false;

        const QString &tp = node->type;
        if (tp == QStringLiteral("Inject")) {
            double val = node->params.value(QStringLiteral("payload"), 1.0).toDouble();
            const double inc = node->params.value(QStringLiteral("stepInc"), 0.0).toDouble();
            if (std::abs(inc) > 1e-12) {
                val += inc;
                node->params[QStringLiteral("payload")] = val;
            }
            outVal = val;
            node->lastDisplay = QStringLiteral("Inject: %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("Comment")) {
            node->lastDisplay = node->params.value(QStringLiteral("note"), QStringLiteral("Note")).toString();
        } else if (tp == QStringLiteral("LinkOut")) {
            const QString bus = node->params.value(QStringLiteral("linkName"), QStringLiteral("bus_a")).toString();
            linkBus_.insert(bus, inVal);
            node->lastDisplay = QStringLiteral("-> [%1] %2").arg(bus).arg(inVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("LinkIn")) {
            const QString bus = node->params.value(QStringLiteral("linkName"), QStringLiteral("bus_a")).toString();
            outVal = linkBus_.value(bus, 0.0);
            node->lastDisplay = QStringLiteral("[%1] -> %2").arg(bus).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("DataBusIn") || tp == QStringLiteral("SerialIn")
                   || tp == QStringLiteral("TcpIn") || tp == QStringLiteral("UdpIn")) {
            const QString ch = node->params.value(QStringLiteral("channel")).toString();
            outVal = (dataBus_ && dataBus_->hasChannel(ch)) ? dataBus_->channelStats(ch).latestValue : 0.0;
            node->lastDisplay = QStringLiteral("%1 -> %2").arg(ch.section('/', -1)).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("MqttIn")) {
            const QString ch = node->params.value(QStringLiteral("topic")).toString();
            outVal = (dataBus_ && dataBus_->hasChannel(ch)) ? dataBus_->channelStats(ch).latestValue : 0.0;
            node->lastDisplay = QStringLiteral("%1: %2").arg(ch.section('/', -1)).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("SignalGen")) {
            const double f = node->params.value(QStringLiteral("freqHz"), 1.0).toDouble();
            const double amp = node->params.value(QStringLiteral("amplitude"), 1.0).toDouble();
            const QString wave = node->params.value(QStringLiteral("wave"), QStringLiteral("sine")).toString().toLower();
            const double phase = std::fmod(f * t, 1.0);
            if (wave == QStringLiteral("square")) {
                outVal = (std::sin(2.0 * std::numbers::pi * f * t) >= 0.0) ? amp : -amp;
            } else if (wave == QStringLiteral("tri") || wave == QStringLiteral("triangle")) {
                outVal = amp * (4.0 * std::abs(phase - 0.5) - 1.0);
            } else if (wave == QStringLiteral("saw") || wave == QStringLiteral("sawtooth")) {
                outVal = amp * (2.0 * phase - 1.0);
            } else if (wave == QStringLiteral("noise")) {
                outVal = amp * (QRandomGenerator::global()->generateDouble() * 2.0 - 1.0);
            } else {
                outVal = amp * std::sin(2.0 * std::numbers::pi * f * t);
            }
            node->lastDisplay = QStringLiteral("%1 %2Hz: %3").arg(wave).arg(f, 0, 'f', 1).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("GainOffset")) {
            const double g = node->params.value(QStringLiteral("gain"), 1.0).toDouble();
            const double o = node->params.value(QStringLiteral("offset"), 0.0).toDouble();
            outVal = inVal * g + o;
            node->lastDisplay = QStringLiteral("y = %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("LowpassIir")) {
            const double alpha = qBound(0.01, node->params.value(QStringLiteral("alpha"), 0.2).toDouble(), 1.0);
            const double prev = lpfState_.value(nid, inVal);
            outVal = prev + alpha * (inVal - prev);
            lpfState_.insert(nid, outVal);
            node->lastDisplay = QStringLiteral("LPF: %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("Threshold")) {
            const double th = node->params.value(QStringLiteral("threshold"), 0.5).toDouble();
            outVal = (inVal >= th) ? 1.0 : 0.0;
            node->lastDisplay = outVal > 0.5 ? QStringLiteral("HIGH (1)") : QStringLiteral("LOW (0)");
        } else if (tp == QStringLiteral("Switch")) {
            const QString op = node->params.value(QStringLiteral("op"), QStringLiteral(">")).toString().trimmed();
            const double th = node->params.value(QStringLiteral("threshold"), 0.0).toDouble();
            bool pass = false;
            if (op == QStringLiteral(">")) pass = inVal > th;
            else if (op == QStringLiteral(">=")) pass = inVal >= th;
            else if (op == QStringLiteral("<")) pass = inVal < th;
            else if (op == QStringLiteral("<=")) pass = inVal <= th;
            else if (op == QStringLiteral("==")) pass = std::abs(inVal - th) < 1e-6;
            else if (op == QStringLiteral("!=")) pass = std::abs(inVal - th) >= 1e-6;
            outVal = pass ? inVal : 0.0;
            node->lastDisplay = QStringLiteral("%1 %2: %3").arg(op).arg(th, 0, 'g', 3).arg(pass ? QStringLiteral("PASS") : QStringLiteral("BLOCK"));
        } else if (tp == QStringLiteral("Change")) {
            const double lo = node->params.value(QStringLiteral("minVal"), -10.0).toDouble();
            const double hi = node->params.value(QStringLiteral("maxVal"), 10.0).toDouble();
            outVal = std::clamp(inVal, std::min(lo, hi), std::max(lo, hi));
            node->lastDisplay = QStringLiteral("Clamp: %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("RangeMap")) {
            const auto inR = parseVector(node->params.value(QStringLiteral("inRange"), QStringLiteral("-1,1")).toString());
            const auto outR = parseVector(node->params.value(QStringLiteral("outRange"), QStringLiteral("0,100")).toString());
            const double i0 = inR.size() > 0 ? inR(0) : -1.0;
            const double i1 = inR.size() > 1 ? inR(1) : 1.0;
            const double o0 = outR.size() > 0 ? outR(0) : 0.0;
            const double o1 = outR.size() > 1 ? outR(1) : 100.0;
            const double span = (std::abs(i1 - i0) > 1e-12) ? (i1 - i0) : 1.0;
            outVal = o0 + ((inVal - i0) / span) * (o1 - o0);
            node->lastDisplay = QStringLiteral("Map: %1").arg(outVal, 0, 'f', 2);
        } else if (tp == QStringLiteral("Template")) {
            QString tpl = node->params.value(QStringLiteral("template"), QStringLiteral("val={{value}}")).toString();
            tpl.replace(QStringLiteral("{{value}}"), QString::number(inVal, 'f', 3));
            outVal = inVal;
            node->lastDisplay = tpl;
        } else if (tp == QStringLiteral("Delay")) {
            const int nDelay = std::clamp(node->params.value(QStringLiteral("samples"), 5).toInt(), 1, 512);
            auto &buf = ringHistory_[nid];
            buf.push_back(inVal);
            if (static_cast<int>(buf.size()) > nDelay) {
                outVal = buf.front();
                buf.pop_front();
            } else {
                outVal = buf.front();
            }
            node->lastDisplay = QStringLiteral("z^-%1: %2").arg(nDelay).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("RateLimit")) {
            const double maxD = std::max(1e-6, node->params.value(QStringLiteral("maxDelta"), 0.15).toDouble());
            const double prev = rateState_.value(nid, inVal);
            const double diff = std::clamp(inVal - prev, -maxD, maxD);
            outVal = prev + diff;
            rateState_.insert(nid, outVal);
            node->lastDisplay = QStringLiteral("Slew: %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("RbeFilter")) {
            const double db = std::max(0.0, node->params.value(QStringLiteral("deadband"), 0.05).toDouble());
            const double prev = rbeState_.value(nid, inVal);
            if (std::abs(inVal - prev) >= db) {
                outVal = inVal;
                rbeState_.insert(nid, outVal);
            } else {
                outVal = prev;
            }
            node->lastDisplay = QStringLiteral("RBE: %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("JsScript")) {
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
        } else if (tp == QStringLiteral("JsonParse")) {
            const QString key = node->params.value(QStringLiteral("key"), QStringLiteral("value")).toString();
            outVal = inVal;
            node->lastDisplay = QStringLiteral("{\"%1\":%2}").arg(key).arg(outVal, 0, 'f', 2);
        } else if (tp == QStringLiteral("CsvParse")) {
            const int col = std::max(0, node->params.value(QStringLiteral("column"), 0).toInt());
            outVal = (col < inVec.size()) ? inVec(col) : inVal;
            node->lastDisplay = QStringLiteral("Col[%1]=%2").arg(col).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("Split")) {
            const int idx = std::max(0, node->params.value(QStringLiteral("index"), 0).toInt());
            outVal = (idx < inVec.size()) ? inVec(idx) : inVal;
            node->lastDisplay = QStringLiteral("v[%1]=%2").arg(idx).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("Join")) {
            const QString mode = node->params.value(QStringLiteral("mode"), QStringLiteral("vec")).toString().toLower();
            if (inVec.size() > 0) {
                outVec = inVec;
                hasOutVec = true;
                if (mode == QStringLiteral("sum")) outVal = inVec.sum();
                else outVal = inVec.mean();
                node->lastDisplay = QStringLiteral("Join %1").arg(formatVecShort(outVec));
            } else {
                node->lastDisplay = QStringLiteral("Join []");
            }
        } else if (tp == QStringLiteral("MathOp")) {
            const QString op = node->params.value(QStringLiteral("op"), QStringLiteral("mul")).toString().toLower().trimmed();
            const double b = (inScalars.size() >= 2) ? inScalars[1]
                                                     : node->params.value(QStringLiteral("operand"), 2.0).toDouble();
            const double a = !inScalars.isEmpty() ? inScalars[0] : 0.0;
            if (op == QStringLiteral("add")) outVal = a + b;
            else if (op == QStringLiteral("sub")) outVal = a - b;
            else if (op == QStringLiteral("mul")) outVal = a * b;
            else if (op == QStringLiteral("div")) outVal = (std::abs(b) > 1e-12) ? (a / b) : 0.0;
            else if (op == QStringLiteral("pow")) outVal = std::pow(a, b);
            else if (op == QStringLiteral("sqrt")) outVal = std::sqrt(std::max(0.0, a));
            else if (op == QStringLiteral("log10")) outVal = std::log10(std::max(1e-12, std::abs(a)));
            else if (op == QStringLiteral("exp")) outVal = std::exp(std::clamp(a, -20.0, 20.0));
            else if (op == QStringLiteral("abs")) outVal = std::abs(a);
            else outVal = a * b;
            node->lastDisplay = QStringLiteral("%1: %2").arg(op).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("TrigOp")) {
            const QString fn = node->params.value(QStringLiteral("func"), QStringLiteral("sin")).toString().toLower().trimmed();
            if (fn == QStringLiteral("cos")) outVal = std::cos(inVal);
            else if (fn == QStringLiteral("tan")) outVal = std::tan(inVal);
            else if (fn == QStringLiteral("asin")) outVal = std::asin(std::clamp(inVal, -1.0, 1.0));
            else if (fn == QStringLiteral("acos")) outVal = std::acos(std::clamp(inVal, -1.0, 1.0));
            else if (fn == QStringLiteral("atan")) outVal = std::atan(inVal);
            else if (fn == QStringLiteral("deg2rad")) outVal = inVal * std::numbers::pi / 180.0;
            else if (fn == QStringLiteral("rad2deg")) outVal = inVal * 180.0 / std::numbers::pi;
            else outVal = std::sin(inVal);
            node->lastDisplay = QStringLiteral("%1: %2").arg(fn).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("VecStats")) {
            const QString metric = node->params.value(QStringLiteral("metric"), QStringLiteral("rms")).toString().toLower().trimmed();
            const int win = std::clamp(node->params.value(QStringLiteral("window"), 20).toInt(), 2, 512);
            auto &buf = ringHistory_[nid];
            buf.push_back(inVal);
            while (static_cast<int>(buf.size()) > win) buf.pop_front();

            Eigen::VectorXd v(static_cast<Eigen::Index>(buf.size()));
            for (std::size_t i = 0; i < buf.size(); ++i) v(static_cast<Eigen::Index>(i)) = buf[i];
            if (metric == QStringLiteral("mean")) outVal = v.mean();
            else if (metric == QStringLiteral("min")) outVal = v.minCoeff();
            else if (metric == QStringLiteral("max")) outVal = v.maxCoeff();
            else if (metric == QStringLiteral("sum")) outVal = v.sum();
            else if (metric == QStringLiteral("l2")) outVal = v.norm();
            else if (metric == QStringLiteral("std")) {
                const double m = v.mean();
                outVal = std::sqrt((v.array() - m).square().mean());
            } else {
                outVal = std::sqrt(v.array().square().mean());
            }
            node->lastDisplay = QStringLiteral("%1(%2): %3").arg(metric.toUpper()).arg(buf.size()).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("MatrixMul")) {
            const Eigen::MatrixXd A = parseMatrix(node->params.value(QStringLiteral("matrix"), QStringLiteral("2,0;0,3")).toString());
            Eigen::VectorXd x;
            if (inVec.size() == A.cols()) {
                x = inVec;
            } else {
                Eigen::VectorXd defX = parseVector(node->params.value(QStringLiteral("vector"), QStringLiteral("1,1")).toString());
                x = Eigen::VectorXd::Constant(A.cols(), preds.isEmpty() ? 1.0 : inVal);
                for (Eigen::Index i = 0; i < std::min(x.size(), defX.size()); ++i) {
                    x(i) = preds.isEmpty() ? defX(i) : (defX(i) * inVal);
                }
            }
            outVec = A * x;
            hasOutVec = true;
            outVal = outVec.norm();
            node->lastDisplay = QStringLiteral("Ax=%1 |%2|").arg(formatVecShort(outVec)).arg(outVal, 0, 'f', 2);
        } else if (tp == QStringLiteral("MatrixInvTrans")) {
            const QString op = node->params.value(QStringLiteral("op"), QStringLiteral("det")).toString().toLower().trimmed();
            Eigen::MatrixXd A = parseMatrix(node->params.value(QStringLiteral("matrix"), QStringLiteral("4,1;2,3")).toString());
            if (!preds.isEmpty() && std::abs(inVal) > 1e-6) {
                A(0, 0) += inVal * 0.1; // live modulation from upstream input if wired
            }
            if (op == QStringLiteral("trace")) {
                outVal = A.trace();
                node->lastDisplay = QStringLiteral("tr(A) = %1").arg(outVal, 0, 'f', 3);
            } else if (op == QStringLiteral("transpose")) {
                const Eigen::MatrixXd At = A.transpose();
                outVal = At.norm();
                outVec = Eigen::Map<const Eigen::VectorXd>(At.data(), At.size());
                hasOutVec = true;
                node->lastDisplay = QStringLiteral("A^T ||F||=%1").arg(outVal, 0, 'f', 3);
            } else if (op == QStringLiteral("inv") && A.rows() == A.cols() && std::abs(A.determinant()) > 1e-9) {
                const Eigen::MatrixXd Ai = A.inverse();
                outVal = Ai.norm();
                outVec = Eigen::Map<const Eigen::VectorXd>(Ai.data(), Ai.size());
                hasOutVec = true;
                node->lastDisplay = QStringLiteral("inv(A) ||%1||").arg(outVal, 0, 'f', 3);
            } else if (op == QStringLiteral("eig") && A.rows() == A.cols()) {
                Eigen::EigenSolver<Eigen::MatrixXd> es(A, false);
                const auto eigs = es.eigenvalues();
                double maxRe = -1e18;
                for (Eigen::Index i = 0; i < eigs.size(); ++i) maxRe = std::max(maxRe, eigs(i).real());
                outVal = maxRe;
                node->lastDisplay = QStringLiteral("max eig=%1").arg(outVal, 0, 'f', 3);
            } else if (A.rows() == A.cols()) {
                outVal = A.determinant();
                node->lastDisplay = QStringLiteral("det(A) = %1").arg(outVal, 0, 'f', 3);
            } else {
                outVal = A.norm();
                node->lastDisplay = QStringLiteral("||A|| = %1").arg(outVal, 0, 'f', 3);
            }
        } else if (tp == QStringLiteral("LinearTransform")) {
            const Eigen::MatrixXd A = parseMatrix(node->params.value(QStringLiteral("matrix"), QStringLiteral("1.05,0.02;0.01,0.98")).toString());
            const Eigen::VectorXd bRaw = parseVector(node->params.value(QStringLiteral("bias"), QStringLiteral("0,0")).toString());
            Eigen::VectorXd b = Eigen::VectorXd::Zero(A.rows());
            for (Eigen::Index i = 0; i < std::min(b.size(), bRaw.size()); ++i) b(i) = bRaw(i);
            Eigen::VectorXd x = Eigen::VectorXd::Constant(A.cols(), inVal);
            for (Eigen::Index i = 0; i < std::min(x.size(), inVec.size()); ++i) x(i) = inVec(i);
            outVec = A * x + b;
            hasOutVec = true;
            outVal = (outVec.size() > 0) ? outVec(0) : 0.0;
            node->lastDisplay = QStringLiteral("Ax+b=%1").arg(formatVecShort(outVec));
        } else if (tp == QStringLiteral("VecNormDot")) {
            const QString op = node->params.value(QStringLiteral("op"), QStringLiteral("dot")).toString().toLower().trimmed();
            const Eigen::VectorXd ref = parseVector(node->params.value(QStringLiteral("refVec"), QStringLiteral("1,0.5")).toString());
            Eigen::VectorXd x = (inVec.size() > 0) ? inVec : Eigen::VectorXd::Constant(ref.size(), inVal);
            const Eigen::Index n = std::min(x.size(), ref.size());
            if (op == QStringLiteral("norm")) {
                outVal = x.norm();
            } else if (op == QStringLiteral("cos")) {
                const double d = x.head(n).norm() * ref.head(n).norm();
                outVal = (d > 1e-12) ? (x.head(n).dot(ref.head(n)) / d) : 0.0;
            } else {
                outVal = x.head(n).dot(ref.head(n));
            }
            node->lastDisplay = QStringLiteral("%1: %2").arg(op).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("FirFilter")) {
            const int taps = std::clamp(node->params.value(QStringLiteral("taps"), 15).toInt(), 3, 63);
            const double fc = node->params.value(QStringLiteral("cutoffHz"), 2.5).toDouble();
            const double fs = node->params.value(QStringLiteral("sampleRateHz"), 20.0).toDouble();
            auto &buf = ringHistory_[nid];
            buf.push_back(inVal);
            while (static_cast<int>(buf.size()) > taps) buf.pop_front();
            dsp::FilterSpec spec;
            spec.filterClass = dsp::FilterClass::FIR;
            spec.bandType = dsp::FilterBandType::Lowpass;
            spec.firWindow = dsp::FirWindowType::Hamming;
            spec.sampleRateHz = std::max(2.0, fs);
            spec.cutoffLowHz = std::clamp(fc, 0.05, 0.48 * spec.sampleRateHz);
            spec.order = taps;
            const auto res = dsp::FilterDesigner::design(spec);
            double acc = 0.0;
            const std::size_t n = std::min(buf.size(), res.firTaps.size());
            for (std::size_t i = 0; i < n; ++i) {
                acc += buf[buf.size() - 1 - i] * res.firTaps[i];
            }
            outVal = acc;
            node->lastDisplay = QStringLiteral("FIR(%1): %2").arg(taps).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("MovingAvg")) {
            const int win = std::clamp(node->params.value(QStringLiteral("window"), 8).toInt(), 1, 256);
            auto &buf = ringHistory_[nid];
            buf.push_back(inVal);
            while (static_cast<int>(buf.size()) > win) buf.pop_front();
            double sum = 0.0;
            for (double v : buf) sum += v;
            outVal = buf.empty() ? 0.0 : (sum / static_cast<double>(buf.size()));
            node->lastDisplay = QStringLiteral("MA(%1): %2").arg(win).arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("FftPeak")) {
            const double fs = std::max(2.0, node->params.value(QStringLiteral("sampleRateHz"), 20.0).toDouble());
            const int win = std::clamp(node->params.value(QStringLiteral("window"), 64).toInt(), 16, 512);
            auto &buf = ringHistory_[nid];
            buf.push_back(inVal);
            while (static_cast<int>(buf.size()) > win) buf.pop_front();
            if (buf.size() >= 16) {
                std::vector<double> frame(buf.begin(), buf.end());
                const auto spec = dsp::FftEngine::computeSpectrum(frame, fs, dsp::FftWindow::Hann);
                outVal = spec.peakFreqHz;
                node->lastDisplay = QStringLiteral("Peak: %1 Hz").arg(outVal, 0, 'f', 2);
            } else {
                outVal = 0.0;
                node->lastDisplay = QStringLiteral("FFT fill %1/%2").arg(buf.size()).arg(win);
            }
        } else if (tp == QStringLiteral("EnvelopeAbs")) {
            const double rel = std::clamp(node->params.value(QStringLiteral("release"), 0.08).toDouble(), 0.01, 0.99);
            const double ax = std::abs(inVal);
            const double prev = envState_.value(nid, 0.0);
            outVal = (ax > prev) ? ax : (prev * (1.0 - rel) + ax * rel);
            envState_.insert(nid, outVal);
            node->lastDisplay = QStringLiteral("Env: %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("Derivative")) {
            const QString mode = node->params.value(QStringLiteral("mode"), QStringLiteral("diff")).toString().toLower();
            const double prevT = prevDerivT_.value(nid, t - 0.05);
            const double dt = std::max(1e-4, t - prevT);
            if (mode == QStringLiteral("integrate")) {
                outVal = integState_.value(nid, 0.0) + inVal * dt;
                integState_.insert(nid, outVal);
                node->lastDisplay = QStringLiteral("∫x dt: %1").arg(outVal, 0, 'f', 3);
            } else {
                const double prevX = prevDerivX_.value(nid, inVal);
                outVal = (inVal - prevX) / dt;
                node->lastDisplay = QStringLiteral("dx/dt: %1").arg(outVal, 0, 'f', 2);
            }
            prevDerivX_.insert(nid, inVal);
            prevDerivT_.insert(nid, t);
        } else if (tp == QStringLiteral("NoiseGate")) {
            const double fl = std::abs(node->params.value(QStringLiteral("floor"), 0.1).toDouble());
            outVal = (std::abs(inVal) >= fl) ? inVal : 0.0;
            node->lastDisplay = QStringLiteral("Gate: %1").arg(outVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("DataBusOut")) {
            const QString ch = node->params.value(QStringLiteral("channel"), QStringLiteral("flow://out")).toString();
            if (dataBus_ && !ch.isEmpty()) {
                dataBus_->publishSample(ch, t, inVal);
            }
            node->lastDisplay = QStringLiteral("%1 = %2").arg(ch.section('/', -1)).arg(inVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("TransportTx") || tp == QStringLiteral("SerialOut")
                   || tp == QStringLiteral("TcpOut") || tp == QStringLiteral("UdpOut")) {
            const QString sid = node->params.value(QStringLiteral("sessionId")).toString();
            QString tpl = node->params.value(QStringLiteral("template"), QStringLiteral("VAL={{value}}\n")).toString();
            tpl.replace(QStringLiteral("{{value}}"), QString::number(inVal, 'f', 4));
            if (transportMgr_ && !sid.isEmpty() && std::abs(inVal - lastTxValue_.value(nid, -1e9)) > 1e-4) {
                transportMgr_->sendToTransport(sid, tpl.toUtf8());
                lastTxValue_.insert(nid, inVal);
            }
            node->lastDisplay = QStringLiteral("TX: %1").arg(inVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("MqttPub")) {
            const QString topic = node->params.value(QStringLiteral("topic")).toString();
            if (mqttClient_ && mqttClient_->isConnected() && !topic.isEmpty()) {
                mqttClient_->publish(topic, QByteArray::number(inVal, 'f', 4));
            }
            node->lastDisplay = QStringLiteral("PUB: %1").arg(inVal, 0, 'f', 3);
        } else if (tp == QStringLiteral("DebugProbe")) {
            const QString pfx = node->params.value(QStringLiteral("prefix")).toString();
            if (inVec.size() > 1) {
                node->lastDisplay = QStringLiteral("%1%2").arg(pfx.isEmpty() ? QString() : pfx + ": ", formatVecShort(inVec));
            } else {
                node->lastDisplay = QStringLiteral("%1%2").arg(pfx.isEmpty() ? QStringLiteral("VAL = ") : pfx + ": ").arg(inVal, 0, 'f', 4);
            }
        }

        node->lastValue = outVal;
        values.insert(nid, outVal);
        if (hasOutVec) vecValues.insert(nid, outVec);
    }

    emit valuesUpdated();
}

void FlowEngine::loadExampleFlow() {
    clear();
    const QString nGen = addNode(QStringLiteral("SignalGen"), 30, 70,
                                 {{QStringLiteral("freqHz"), 0.8}, {QStringLiteral("amplitude"), 1.5}});
    const QString nLpf = addNode(QStringLiteral("LowpassIir"), 260, 40,
                                 {{QStringLiteral("alpha"), 0.25}});
    const QString nMat = addNode(QStringLiteral("LinearTransform"), 260, 175,
                                 {{QStringLiteral("matrix"), QStringLiteral("1.2,0.1;0.0,0.8")},
                                  {QStringLiteral("bias"), QStringLiteral("0.1,0.0")}});
    const QString nStats = addNode(QStringLiteral("VecStats"), 500, 175,
                                   {{QStringLiteral("metric"), QStringLiteral("rms")},
                                    {QStringLiteral("window"), 20}});
    const QString nOut = addNode(QStringLiteral("DataBusOut"), 500, 40,
                                 {{QStringLiteral("channel"), QStringLiteral("flow://smoothed_signal")}});
    const QString nDbg = addNode(QStringLiteral("DebugProbe"), 730, 175);

    addEdge(nGen, nLpf);
    addEdge(nGen, nMat);
    addEdge(nLpf, nOut);
    addEdge(nMat, nStats);
    addEdge(nStats, nDbg);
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
        o[QStringLiteral("width")] = n.width;
        o[QStringLiteral("height")] = n.height;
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
        const auto info = infoForType(n.type);
        n.title = o.value(QStringLiteral("title")).toString(info.label);
        n.x = o.value(QStringLiteral("x")).toDouble();
        n.y = o.value(QStringLiteral("y")).toDouble();
        n.width = o.value(QStringLiteral("width")).toDouble(178.0);
        n.height = o.value(QStringLiteral("height")).toDouble(78.0);
        n.params = o.value(QStringLiteral("params")).toObject().toVariantMap();
        n.hasInputPort = info.hasInput;
        n.hasOutputPort = info.hasOutput;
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
