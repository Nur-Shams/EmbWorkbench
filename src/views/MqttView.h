#pragma once

#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "decoders/JsonDecoder.h"
#include "transports/MqttClient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTreeWidget>
#include <QWidget>

namespace emb {

class MqttModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit MqttModule(DataBus *dataBus, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("mqtt"); }
    QString title() const override { return QStringLiteral("MQTT Client"); }
    QString tooltip() const override { return QStringLiteral("MQTT 3.1.1 Broker Explorer, Topic Tree & DataBus Bridge"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

    MqttClient *client() const { return client_; }
    void prefillBroker(const QString &host, quint16 port);

private slots:
    void onConnectClicked();
    void onSubscribeClicked();
    void onPublishClicked();
    void onMessageReceived(const QString &topic, const QByteArray &payload, quint8 qos, bool retain);
    void onTopicSelected(QTreeWidgetItem *item, int column);
    void onBindTopicToCharts();

private:
    QTreeWidgetItem *ensureTopicTreePath(const QString &topic);

    DataBus *dataBus_;
    MqttClient *client_ = nullptr;
    JsonDecoder jsonDecoder_;

    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    // Connection controls (Side Bar)
    QLineEdit *hostEdit_ = nullptr;
    QSpinBox *portSpin_ = nullptr;
    QLineEdit *clientIdEdit_ = nullptr;
    QLineEdit *userEdit_ = nullptr;
    QLineEdit *passEdit_ = nullptr;
    QCheckBox *tlsCheck_ = nullptr;
    QPushButton *connectBtn_ = nullptr;
    QLabel *statusLabel_ = nullptr;

    // Subscriptions (Side Bar)
    QLineEdit *subFilterEdit_ = nullptr;
    QComboBox *subQosCombo_ = nullptr;
    QListWidget *subList_ = nullptr;
    QCheckBox *autoPlotAllCheck_ = nullptr;

    // Topic Tree & Inspector (Main)
    QTreeWidget *topicTree_ = nullptr;
    QPlainTextEdit *payloadView_ = nullptr;
    QLabel *selectedTopicLabel_ = nullptr;
    QPushButton *bindChartBtn_ = nullptr;

    // Publisher (Main bottom)
    QLineEdit *pubTopicEdit_ = nullptr;
    QComboBox *pubQosCombo_ = nullptr;
    QCheckBox *pubRetainCheck_ = nullptr;
    QPlainTextEdit *pubPayloadEdit_ = nullptr;

    QHash<QString, QByteArray> latestPayloads_;
    QHash<QString, int> topicCounts_;
    QSet<QString> boundTopics_;
};

} // namespace emb
