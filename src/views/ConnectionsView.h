#pragma once

#include "core/ModuleInterface.h"
#include "transports/NetworkFinder.h"
#include "transports/TransportManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QObject>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

namespace emb {

class ConnectionsModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit ConnectionsModule(TransportManager *transportMgr, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("connections"); }
    QString title() const override { return QStringLiteral("Connections & Net"); }
    QString tooltip() const override { return QStringLiteral("Serial / TCP / UDP Interfaces & Network Finder"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

signals:
    void openMqttBrokerRequested(const QString &host, quint16 port);

public slots:
    void refreshSerialPorts();
    void refreshNetworkInterfaces();
    void refreshActiveSessions();

private slots:
    void onConnectSerial();
    void onConnectTcp();
    void onConnectUdp();
    void onDisconnectSelected();
    void onToggleSimulator(bool checked);

    // Network Finder slots
    void onMdnsScan();
    void onUdpBeaconScan();
    void onSubnetScan();
    void onStopScan();
    void onDeviceFound(const emb::DiscoveredDevice &device);
    void onConnectDiscovered();

private:
    static DecoderType decoderFromCombo(const QComboBox *combo);
    static void populateDecoderCombo(QComboBox *combo);

    TransportManager *transportMgr_;
    NetworkFinder *networkFinder_ = nullptr;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    // Side bar widgets
    QListWidget *activeList_ = nullptr;
    QPushButton *disconnectBtn_ = nullptr;
    QPushButton *simToggleBtn_ = nullptr;

    // Serial tab
    QComboBox *serialPortCombo_ = nullptr;
    QComboBox *serialBaudCombo_ = nullptr;
    QComboBox *serialDataBitsCombo_ = nullptr;
    QComboBox *serialParityCombo_ = nullptr;
    QComboBox *serialStopBitsCombo_ = nullptr;
    QComboBox *serialDecoderCombo_ = nullptr;
    QCheckBox *serialDtrCheck_ = nullptr;
    QCheckBox *serialRtsCheck_ = nullptr;

    // TCP tab
    QComboBox *tcpModeCombo_ = nullptr;
    QLineEdit *tcpHostEdit_ = nullptr;
    QSpinBox *tcpPortSpin_ = nullptr;
    QComboBox *tcpDecoderCombo_ = nullptr;

    // UDP tab
    QLineEdit *udpBindEdit_ = nullptr;
    QSpinBox *udpLocalPortSpin_ = nullptr;
    QLineEdit *udpRemoteHostEdit_ = nullptr;
    QSpinBox *udpRemotePortSpin_ = nullptr;
    QComboBox *udpDecoderCombo_ = nullptr;

    // Network Finder tab
    QLineEdit *subnetPrefixEdit_ = nullptr;
    QLineEdit *scanPortsEdit_ = nullptr;
    QLineEdit *udpProbePayloadEdit_ = nullptr;
    QSpinBox *udpProbePortSpin_ = nullptr;
    QProgressBar *scanProgressBar_ = nullptr;
    QLabel *scanStatusLabel_ = nullptr;
    QTableWidget *discoveredTable_ = nullptr;

    // Network interfaces table
    QTableWidget *netTable_ = nullptr;
};

} // namespace emb
