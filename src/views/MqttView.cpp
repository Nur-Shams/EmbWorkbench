#include "views/MqttView.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QScrollArea>
#include <QSplitter>
#include <QVBoxLayout>

namespace emb {

MqttModule::MqttModule(DataBus *dataBus, QWidget *parent)
    : QObject(parent), dataBus_(dataBus) {
    client_ = new MqttClient(this);

    // ---- Side Bar: Broker Config + Subscriptions ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(8);

    auto *brokerGrp = new QGroupBox(QStringLiteral("MQTT Broker"), sbInner);
    auto *bForm = new QFormLayout(brokerGrp);
    bForm->setSpacing(6);

    hostEdit_ = new QLineEdit(QStringLiteral("127.0.0.1"), brokerGrp);
    portSpin_ = new QSpinBox(brokerGrp);
    portSpin_->setRange(1, 65535);
    portSpin_->setValue(1883);
    clientIdEdit_ = new QLineEdit(QStringLiteral("EmbWorkbench_01"), brokerGrp);
    userEdit_ = new QLineEdit(brokerGrp);
    userEdit_->setPlaceholderText(QStringLiteral("Optional"));
    passEdit_ = new QLineEdit(brokerGrp);
    passEdit_->setEchoMode(QLineEdit::Password);
    passEdit_->setPlaceholderText(QStringLiteral("Optional"));
    tlsCheck_ = new QCheckBox(QStringLiteral("Use TLS / SSL (8883)"), brokerGrp);
    connectBtn_ = new QPushButton(QStringLiteral("Connect Broker"), brokerGrp);
    statusLabel_ = new QLabel(QStringLiteral("Status: Disconnected"), brokerGrp);
    statusLabel_->setStyleSheet(QStringLiteral("color: #9e9e9e; font-size: 11px;"));

    bForm->addRow(QStringLiteral("Host:"), hostEdit_);
    bForm->addRow(QStringLiteral("Port:"), portSpin_);
    bForm->addRow(QStringLiteral("Client ID:"), clientIdEdit_);
    bForm->addRow(QStringLiteral("User:"), userEdit_);
    bForm->addRow(QStringLiteral("Pass:"), passEdit_);
    bForm->addRow(tlsCheck_);
    bForm->addRow(connectBtn_);
    bForm->addRow(statusLabel_);
    sbLayout->addWidget(brokerGrp);

    auto *subGrp = new QGroupBox(QStringLiteral("Subscriptions"), sbInner);
    auto *subLayout = new QVBoxLayout(subGrp);
    subLayout->setSpacing(6);
    subFilterEdit_ = new QLineEdit(QStringLiteral("#"), subGrp);
    subFilterEdit_->setPlaceholderText(QStringLiteral("e.g. sensor/# or mcu/+/telemetry"));
    auto *subRow = new QHBoxLayout();
    subQosCombo_ = new QComboBox(subGrp);
    subQosCombo_->addItems({QStringLiteral("QoS 0"), QStringLiteral("QoS 1")});
    auto *subBtn = new QPushButton(QStringLiteral("Subscribe"), subGrp);
    subRow->addWidget(subQosCombo_);
    subRow->addWidget(subBtn, 1);
    subList_ = new QListWidget(subGrp);
    subList_->setMaximumHeight(120);
    autoPlotAllCheck_ = new QCheckBox(QStringLiteral("Auto-bridge numeric/JSON to DataBus"), subGrp);
    autoPlotAllCheck_->setChecked(true);

    subLayout->addWidget(subFilterEdit_);
    subLayout->addLayout(subRow);
    subLayout->addWidget(subList_);
    subLayout->addWidget(autoPlotAllCheck_);
    sbLayout->addWidget(subGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main View: Topic Tree | Payload Inspector + Publisher ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(8);

    auto *hSplit = new QSplitter(Qt::Horizontal, mainView_);

    // Left: Hierarchical Topic Tree
    auto *treePanel = new QWidget(hSplit);
    auto *treeLayout = new QVBoxLayout(treePanel);
    treeLayout->setContentsMargins(0, 0, 0, 0);
    auto *treeHeader = new QHBoxLayout();
    auto *treeLbl = new QLabel(QStringLiteral("Live MQTT Topic Explorer"), treePanel);
    treeLbl->setStyleSheet(QStringLiteral("font-weight: 600;"));
    auto *clearTreeBtn = new QPushButton(QStringLiteral("Clear Tree"), treePanel);
    clearTreeBtn->setProperty("secondary", true);
    treeHeader->addWidget(treeLbl);
    treeHeader->addStretch();
    treeHeader->addWidget(clearTreeBtn);
    treeLayout->addLayout(treeHeader);

    topicTree_ = new QTreeWidget(treePanel);
    topicTree_->setHeaderLabels({QStringLiteral("Topic"), QStringLiteral("Value Preview"),
                                 QStringLiteral("Msgs"), QStringLiteral("QoS")});
    topicTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    topicTree_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    topicTree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    topicTree_->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    treeLayout->addWidget(topicTree_, 1);

    // Right: Payload Inspector & Publisher
    auto *rightPanel = new QWidget(hSplit);
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(6, 0, 0, 0);
    rightLayout->setSpacing(8);

    auto *inspHeader = new QHBoxLayout();
    selectedTopicLabel_ = new QLabel(QStringLiteral("Select a topic to inspect payload"), rightPanel);
    selectedTopicLabel_->setStyleSheet(QStringLiteral("font-weight: 600;"));
    bindChartBtn_ = new QPushButton(QStringLiteral("Pin to Charts"), rightPanel);
    bindChartBtn_->setProperty("secondary", true);
    inspHeader->addWidget(selectedTopicLabel_, 1);
    inspHeader->addWidget(bindChartBtn_);
    rightLayout->addLayout(inspHeader);

    payloadView_ = new QPlainTextEdit(rightPanel);
    payloadView_->setReadOnly(true);
    payloadView_->setPlaceholderText(QStringLiteral("Incoming JSON / UTF-8 / Hex payload preview..."));
    rightLayout->addWidget(payloadView_, 2);

    auto *pubGrp = new QGroupBox(QStringLiteral("Publish Message / MCU Command"), rightPanel);
    auto *pubLayout = new QVBoxLayout(pubGrp);
    auto *pubTopRow = new QHBoxLayout();
    pubTopicEdit_ = new QLineEdit(QStringLiteral("mcu/cmd"), pubGrp);
    pubQosCombo_ = new QComboBox(pubGrp);
    pubQosCombo_->addItems({QStringLiteral("QoS 0"), QStringLiteral("QoS 1")});
    pubRetainCheck_ = new QCheckBox(QStringLiteral("Retain"), pubGrp);
    auto *pubBtn = new QPushButton(QStringLiteral("Publish"), pubGrp);
    pubTopRow->addWidget(new QLabel(QStringLiteral("Topic:"), pubGrp));
    pubTopRow->addWidget(pubTopicEdit_, 1);
    pubTopRow->addWidget(pubQosCombo_);
    pubTopRow->addWidget(pubRetainCheck_);
    pubTopRow->addWidget(pubBtn);
    pubLayout->addLayout(pubTopRow);

    pubPayloadEdit_ = new QPlainTextEdit(pubGrp);
    pubPayloadEdit_->setPlainText(QStringLiteral("{\"cmd\": \"ping\", \"id\": 1}"));
    pubPayloadEdit_->setMaximumHeight(110);
    pubLayout->addWidget(pubPayloadEdit_);
    rightLayout->addWidget(pubGrp, 1);

    hSplit->addWidget(treePanel);
    hSplit->addWidget(rightPanel);
    hSplit->setSizes({520, 480});
    mainLayout->addWidget(hSplit, 1);

    // Signals
    connect(connectBtn_, &QPushButton::clicked, this, &MqttModule::onConnectClicked);
    connect(subBtn, &QPushButton::clicked, this, &MqttModule::onSubscribeClicked);
    connect(pubBtn, &QPushButton::clicked, this, &MqttModule::onPublishClicked);
    connect(bindChartBtn_, &QPushButton::clicked, this, &MqttModule::onBindTopicToCharts);
    connect(clearTreeBtn, &QPushButton::clicked, this, [this]() {
        topicTree_->clear();
        latestPayloads_.clear();
        topicCounts_.clear();
    });
    connect(topicTree_, &QTreeWidget::itemClicked, this, &MqttModule::onTopicSelected);

    connect(client_, &MqttClient::connected, this, [this]() {
        statusLabel_->setText(QStringLiteral("Status: Connected to %1:%2").arg(hostEdit_->text()).arg(portSpin_->value()));
        statusLabel_->setStyleSheet(QStringLiteral("color: #4ec9b0; font-size: 11px; font-weight: 600;"));
        connectBtn_->setText(QStringLiteral("Disconnect"));
        connectBtn_->setProperty("danger", true);
        connectBtn_->style()->polish(connectBtn_);
    });
    connect(client_, &MqttClient::disconnected, this, [this]() {
        statusLabel_->setText(QStringLiteral("Status: Disconnected"));
        statusLabel_->setStyleSheet(QStringLiteral("color: #9e9e9e; font-size: 11px;"));
        connectBtn_->setText(QStringLiteral("Connect Broker"));
        connectBtn_->setProperty("danger", false);
        connectBtn_->style()->polish(connectBtn_);
    });
    connect(client_, &MqttClient::errorOccurred, this, [this](const QString &err) {
        statusLabel_->setText(QStringLiteral("Error: %1").arg(err));
        statusLabel_->setStyleSheet(QStringLiteral("color: #f44747; font-size: 11px;"));
    });
    connect(client_, &MqttClient::messageReceived, this, &MqttModule::onMessageReceived);
}

QString MqttModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<circle cx='6' cy='18' r='2.5'/>"
        "<path d='M6 11a7 7 0 0 1 7 7M6 5a13 13 0 0 1 13 13'/>"
        "</svg>");
}

void MqttModule::prefillBroker(const QString &host, quint16 port) {
    hostEdit_->setText(host);
    portSpin_->setValue(port);
}

void MqttModule::onConnectClicked() {
    if (client_->isConnected()) {
        client_->disconnectFromBroker();
        return;
    }
    MqttConnectOptions opts;
    opts.host = hostEdit_->text().trimmed();
    opts.port = static_cast<quint16>(portSpin_->value());
    opts.clientId = clientIdEdit_->text().trimmed();
    opts.username = userEdit_->text();
    opts.password = passEdit_->text();
    opts.useTls = tlsCheck_->isChecked();
    statusLabel_->setText(QStringLiteral("Status: Connecting..."));
    client_->connectToBroker(opts);
}

void MqttModule::onSubscribeClicked() {
    const QString filter = subFilterEdit_->text().trimmed();
    if (filter.isEmpty()) return;
    client_->subscribe(filter, static_cast<quint8>(subQosCombo_->currentIndex()));
    if (subList_->findItems(filter, Qt::MatchExactly).isEmpty()) {
        subList_->addItem(filter);
    }
}

void MqttModule::onPublishClicked() {
    client_->publish(pubTopicEdit_->text().trimmed(),
                     pubPayloadEdit_->toPlainText().toUtf8(),
                     static_cast<quint8>(pubQosCombo_->currentIndex()),
                     pubRetainCheck_->isChecked());
}

QTreeWidgetItem *MqttModule::ensureTopicTreePath(const QString &topic) {
    const QStringList parts = topic.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QTreeWidgetItem *parentItem = nullptr;
    QString cumulative;
    for (const QString &part : parts) {
        cumulative = cumulative.isEmpty() ? part : (cumulative + QLatin1Char('/') + part);
        QTreeWidgetItem *found = nullptr;
        const int count = parentItem ? parentItem->childCount() : topicTree_->topLevelItemCount();
        for (int i = 0; i < count; ++i) {
            QTreeWidgetItem *child = parentItem ? parentItem->child(i) : topicTree_->topLevelItem(i);
            if (child->text(0) == part) {
                found = child;
                break;
            }
        }
        if (!found) {
            found = parentItem ? new QTreeWidgetItem(parentItem) : new QTreeWidgetItem(topicTree_);
            found->setText(0, part);
            found->setData(0, Qt::UserRole, cumulative);
            found->setExpanded(true);
        }
        parentItem = found;
    }
    return parentItem;
}

void MqttModule::onMessageReceived(const QString &topic, const QByteArray &payload, quint8 qos, bool retain) {
    latestPayloads_.insert(topic, payload);
    const int count = topicCounts_.value(topic, 0) + 1;
    topicCounts_.insert(topic, count);

    if (QTreeWidgetItem *item = ensureTopicTreePath(topic)) {
        item->setText(1, QString::fromUtf8(payload).simplified().left(80));
        item->setText(2, QString::number(count));
        item->setText(3, retain ? QStringLiteral("Q%1 R").arg(qos) : QStringLiteral("Q%1").arg(qos));
    }

    if (selectedTopicLabel_->property("topic").toString() == topic) {
        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
        if (err.error == QJsonParseError::NoError && !doc.isNull()) {
            payloadView_->setPlainText(QString::fromUtf8(doc.toJson(QJsonDocument::Indented)));
        } else {
            payloadView_->setPlainText(QString::fromUtf8(payload));
        }
    }

    // Bridge numeric or JSON telemetry to DataBus
    if (autoPlotAllCheck_->isChecked() || boundTopics_.contains(topic)) {
        const double ts = dataBus_->elapsedSeconds();
        bool numOk = false;
        const double scalar = QString::fromUtf8(payload).trimmed().toDouble(&numOk);
        if (numOk) {
            dataBus_->publishSample(QStringLiteral("mqtt://%1").arg(topic), ts, scalar);
        } else {
            jsonDecoder_.reset();
            const auto samples = jsonDecoder_.feed(payload, ts);
            for (const auto &s : samples) {
                dataBus_->publishSample(QStringLiteral("mqtt://%1/%2").arg(topic, s.label), s.timestampSec, s.value);
            }
        }
    }
}

void MqttModule::onTopicSelected(QTreeWidgetItem *item, int) {
    if (!item) return;
    const QString fullTopic = item->data(0, Qt::UserRole).toString();
    selectedTopicLabel_->setText(QStringLiteral("Topic: %1").arg(fullTopic));
    selectedTopicLabel_->setProperty("topic", fullTopic);

    const QByteArray payload = latestPayloads_.value(fullTopic);
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
    if (err.error == QJsonParseError::NoError && !doc.isNull()) {
        payloadView_->setPlainText(QString::fromUtf8(doc.toJson(QJsonDocument::Indented)));
    } else {
        payloadView_->setPlainText(QString::fromUtf8(payload));
    }
}

void MqttModule::onBindTopicToCharts() {
    const QString topic = selectedTopicLabel_->property("topic").toString();
    if (!topic.isEmpty()) {
        boundTopics_.insert(topic);
        if (latestPayloads_.contains(topic)) {
            onMessageReceived(topic, latestPayloads_.value(topic), 0, false);
        }
    }
}

} // namespace emb
