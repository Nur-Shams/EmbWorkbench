#include "views/ConnectionsView.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QNetworkInterface>
#include <QSerialPortInfo>
#include <QTabWidget>
#include <QVBoxLayout>

namespace emb {

ConnectionsModule::ConnectionsModule(TransportManager *transportMgr, QWidget *parent)
    : QObject(parent), transportMgr_(transportMgr) {
    // ---- Side Bar: Active Transports & Virtual Simulator ----
    sideBar_ = new QWidget(parent);
    auto *sbLayout = new QVBoxLayout(sideBar_);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(8);

    auto *sbTitle = new QLabel(QStringLiteral("ACTIVE SESSIONS"), sideBar_);
    sbTitle->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 600; color: #9e9e9e;"));
    sbLayout->addWidget(sbTitle);

    activeList_ = new QListWidget(sideBar_);
    sbLayout->addWidget(activeList_, 1);

    disconnectBtn_ = new QPushButton(QStringLiteral("Disconnect Selected"), sideBar_);
    disconnectBtn_->setProperty("danger", true);
    sbLayout->addWidget(disconnectBtn_);

    auto *simGroup = new QGroupBox(QStringLiteral("Offline Test Signal"), sideBar_);
    auto *simLayout = new QVBoxLayout(simGroup);
    simToggleBtn_ = new QPushButton(QStringLiteral("Start Demo Simulator"), simGroup);
    simToggleBtn_->setCheckable(true);
    simToggleBtn_->setProperty("secondary", true);
    auto *simHint = new QLabel(QStringLiteral("Streams 200 Hz raw + FIR filtered + residual channels into DataBus."), simGroup);
    simHint->setWordWrap(true);
    simHint->setStyleSheet(QStringLiteral("font-size: 11px; color: #9e9e9e;"));
    simLayout->addWidget(simToggleBtn_);
    simLayout->addWidget(simHint);
    sbLayout->addWidget(simGroup);

    // ---- Main Workspace: Serial / TCP / UDP + Local Interfaces ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    auto *tabs = new QTabWidget(mainView_);

    // 1. Serial Tab
    auto *serialPage = new QWidget(tabs);
    auto *serialForm = new QFormLayout(serialPage);
    serialForm->setContentsMargins(16, 16, 16, 16);
    serialForm->setSpacing(10);

    auto *portRow = new QHBoxLayout();
    serialPortCombo_ = new QComboBox(serialPage);
    serialPortCombo_->setEditable(true);
    auto *refreshPortsBtn = new QPushButton(QStringLiteral("Refresh"), serialPage);
    refreshPortsBtn->setProperty("secondary", true);
    portRow->addWidget(serialPortCombo_, 1);
    portRow->addWidget(refreshPortsBtn);
    serialForm->addRow(QStringLiteral("Serial Port:"), portRow);

    serialBaudCombo_ = new QComboBox(serialPage);
    serialBaudCombo_->setEditable(true);
    serialBaudCombo_->addItems({
        QStringLiteral("9600"), QStringLiteral("19200"), QStringLiteral("38400"),
        QStringLiteral("57600"), QStringLiteral("115200"), QStringLiteral("230400"),
        QStringLiteral("460800"), QStringLiteral("921600"), QStringLiteral("1000000"),
        QStringLiteral("2000000")
    });
    serialBaudCombo_->setCurrentText(QStringLiteral("115200"));
    serialForm->addRow(QStringLiteral("Baud Rate:"), serialBaudCombo_);

    auto *fmtRow = new QHBoxLayout();
    serialDataBitsCombo_ = new QComboBox(serialPage);
    serialDataBitsCombo_->addItems({QStringLiteral("8"), QStringLiteral("7"), QStringLiteral("6"), QStringLiteral("5")});
    serialParityCombo_ = new QComboBox(serialPage);
    serialParityCombo_->addItem(QStringLiteral("None"), 0);
    serialParityCombo_->addItem(QStringLiteral("Even"), 2);
    serialParityCombo_->addItem(QStringLiteral("Odd"), 3);
    serialStopBitsCombo_ = new QComboBox(serialPage);
    serialStopBitsCombo_->addItems({QStringLiteral("1"), QStringLiteral("2")});
    fmtRow->addWidget(new QLabel(QStringLiteral("Data:"), serialPage));
    fmtRow->addWidget(serialDataBitsCombo_);
    fmtRow->addWidget(new QLabel(QStringLiteral("Parity:"), serialPage));
    fmtRow->addWidget(serialParityCombo_);
    fmtRow->addWidget(new QLabel(QStringLiteral("Stop:"), serialPage));
    fmtRow->addWidget(serialStopBitsCombo_);
    fmtRow->addStretch();
    serialForm->addRow(QStringLiteral("Frame Format:"), fmtRow);

    auto *ctrlRow = new QHBoxLayout();
    serialDtrCheck_ = new QCheckBox(QStringLiteral("DTR"), serialPage);
    serialDtrCheck_->setChecked(true);
    serialRtsCheck_ = new QCheckBox(QStringLiteral("RTS"), serialPage);
    ctrlRow->addWidget(serialDtrCheck_);
    ctrlRow->addWidget(serialRtsCheck_);
    ctrlRow->addStretch();
    serialForm->addRow(QStringLiteral("Modem Lines:"), ctrlRow);

    serialDecoderCombo_ = new QComboBox(serialPage);
    populateDecoderCombo(serialDecoderCombo_);
    serialForm->addRow(QStringLiteral("Protocol Decoder:"), serialDecoderCombo_);

    auto *connectSerialBtn = new QPushButton(QStringLiteral("Open Serial Connection"), serialPage);
    serialForm->addRow(QString(), connectSerialBtn);
    tabs->addTab(serialPage, QStringLiteral("Serial / USB-CDC"));

    // 2. TCP Tab
    auto *tcpPage = new QWidget(tabs);
    auto *tcpForm = new QFormLayout(tcpPage);
    tcpForm->setContentsMargins(16, 16, 16, 16);
    tcpForm->setSpacing(10);

    tcpModeCombo_ = new QComboBox(tcpPage);
    tcpModeCombo_->addItem(QStringLiteral("TCP Client (Connect to Device)"), static_cast<int>(TransportKind::TcpClient));
    tcpModeCombo_->addItem(QStringLiteral("TCP Server (Listen for Devices)"), static_cast<int>(TransportKind::TcpServer));
    tcpForm->addRow(QStringLiteral("Mode:"), tcpModeCombo_);

    tcpHostEdit_ = new QLineEdit(QStringLiteral("127.0.0.1"), tcpPage);
    tcpForm->addRow(QStringLiteral("Host / Bind IP:"), tcpHostEdit_);

    tcpPortSpin_ = new QSpinBox(tcpPage);
    tcpPortSpin_->setRange(1, 65535);
    tcpPortSpin_->setValue(9000);
    tcpForm->addRow(QStringLiteral("Port:"), tcpPortSpin_);

    tcpDecoderCombo_ = new QComboBox(tcpPage);
    populateDecoderCombo(tcpDecoderCombo_);
    tcpForm->addRow(QStringLiteral("Protocol Decoder:"), tcpDecoderCombo_);

    auto *connectTcpBtn = new QPushButton(QStringLiteral("Start TCP Session"), tcpPage);
    tcpForm->addRow(QString(), connectTcpBtn);
    tabs->addTab(tcpPage, QStringLiteral("TCP Client / Server"));

    // 3. UDP Tab
    auto *udpPage = new QWidget(tabs);
    auto *udpForm = new QFormLayout(udpPage);
    udpForm->setContentsMargins(16, 16, 16, 16);
    udpForm->setSpacing(10);

    udpBindEdit_ = new QLineEdit(QStringLiteral("0.0.0.0"), udpPage);
    udpForm->addRow(QStringLiteral("Local Bind IP:"), udpBindEdit_);

    udpLocalPortSpin_ = new QSpinBox(udpPage);
    udpLocalPortSpin_->setRange(1, 65535);
    udpLocalPortSpin_->setValue(5000);
    udpForm->addRow(QStringLiteral("Local Listen Port:"), udpLocalPortSpin_);

    udpRemoteHostEdit_ = new QLineEdit(QStringLiteral("127.0.0.1"), udpPage);
    udpForm->addRow(QStringLiteral("Target Send IP:"), udpRemoteHostEdit_);

    udpRemotePortSpin_ = new QSpinBox(udpPage);
    udpRemotePortSpin_->setRange(1, 65535);
    udpRemotePortSpin_->setValue(5001);
    udpForm->addRow(QStringLiteral("Target Send Port:"), udpRemotePortSpin_);

    udpDecoderCombo_ = new QComboBox(udpPage);
    populateDecoderCombo(udpDecoderCombo_);
    udpForm->addRow(QStringLiteral("Protocol Decoder:"), udpDecoderCombo_);

    auto *connectUdpBtn = new QPushButton(QStringLiteral("Open UDP Socket"), udpPage);
    udpForm->addRow(QString(), connectUdpBtn);
    tabs->addTab(udpPage, QStringLiteral("UDP Unicast / Broadcast"));

    mainLayout->addWidget(tabs);

    // Local Network Interfaces Preview (Foundation for Phase 1 Network Finder)
    auto *netGroup = new QGroupBox(QStringLiteral("Local Network Interfaces (Network Finder Foundation)"), mainView_);
    auto *netLayout = new QVBoxLayout(netGroup);

    auto *netHeaderRow = new QHBoxLayout();
    auto *netHint = new QLabel(QStringLiteral("Active host NICs & subnets. Phase 1 adds mDNS, UDP beacon probe, and LAN port scanner."), netGroup);
    netHint->setStyleSheet(QStringLiteral("color: #9e9e9e; font-size: 12px;"));
    auto *refreshNetBtn = new QPushButton(QStringLiteral("Refresh NICs"), netGroup);
    refreshNetBtn->setProperty("secondary", true);
    netHeaderRow->addWidget(netHint, 1);
    netHeaderRow->addWidget(refreshNetBtn);
    netLayout->addLayout(netHeaderRow);

    netTable_ = new QTableWidget(0, 4, netGroup);
    netTable_->setHorizontalHeaderLabels({QStringLiteral("Interface"), QStringLiteral("IPv4 Address"),
                                          QStringLiteral("Netmask"), QStringLiteral("MAC Address")});
    netTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    netTable_->verticalHeader()->setVisible(false);
    netTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    netTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    netLayout->addWidget(netTable_);

    mainLayout->addWidget(netGroup, 1);

    // Connections
    connect(refreshPortsBtn, &QPushButton::clicked, this, &ConnectionsModule::refreshSerialPorts);
    connect(refreshNetBtn, &QPushButton::clicked, this, &ConnectionsModule::refreshNetworkInterfaces);
    connect(connectSerialBtn, &QPushButton::clicked, this, &ConnectionsModule::onConnectSerial);
    connect(connectTcpBtn, &QPushButton::clicked, this, &ConnectionsModule::onConnectTcp);
    connect(connectUdpBtn, &QPushButton::clicked, this, &ConnectionsModule::onConnectUdp);
    connect(disconnectBtn_, &QPushButton::clicked, this, &ConnectionsModule::onDisconnectSelected);
    connect(simToggleBtn_, &QPushButton::toggled, this, &ConnectionsModule::onToggleSimulator);
    connect(transportMgr_, &TransportManager::sessionsChanged, this, &ConnectionsModule::refreshActiveSessions);

    refreshSerialPorts();
    refreshNetworkInterfaces();
    refreshActiveSessions();
}

QString ConnectionsModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M9 2v4M15 2v4M7 6h10v5a5 5 0 0 1-10 0V6zM12 16v6'/>"
        "</svg>");
}

void ConnectionsModule::populateDecoderCombo(QComboBox *combo) {
    combo->addItem(QStringLiteral("ASCII Key-Value / CSV"), static_cast<int>(DecoderType::AsciiKvCsv));
    combo->addItem(QStringLiteral("JSON Telemetry"), static_cast<int>(DecoderType::JsonLines));
    combo->addItem(QStringLiteral("Binary Framed (CRC16)"), static_cast<int>(DecoderType::BinaryFrame));
}

DecoderType ConnectionsModule::decoderFromCombo(const QComboBox *combo) {
    return static_cast<DecoderType>(combo->currentData().toInt());
}

void ConnectionsModule::refreshSerialPorts() {
    const QString prev = serialPortCombo_->currentText();
    serialPortCombo_->clear();
    const auto ports = QSerialPortInfo::availablePorts();
    for (const auto &info : ports) {
        const QString desc = info.description().isEmpty()
                                 ? info.portName()
                                 : QStringLiteral("%1 (%2)").arg(info.portName(), info.description());
        serialPortCombo_->addItem(desc, info.portName());
    }
    if (ports.isEmpty()) {
        serialPortCombo_->addItem(QStringLiteral("/dev/ttyUSB0"), QStringLiteral("/dev/ttyUSB0"));
    } else if (!prev.isEmpty()) {
        const int idx = serialPortCombo_->findText(prev);
        if (idx >= 0) serialPortCombo_->setCurrentIndex(idx);
    }
}

void ConnectionsModule::refreshNetworkInterfaces() {
    netTable_->setRowCount(0);
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const auto &iface : ifaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp)) continue;
        for (const auto &entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol) continue;
            const int row = netTable_->rowCount();
            netTable_->insertRow(row);
            netTable_->setItem(row, 0, new QTableWidgetItem(iface.humanReadableName()));
            netTable_->setItem(row, 1, new QTableWidgetItem(entry.ip().toString()));
            netTable_->setItem(row, 2, new QTableWidgetItem(entry.netmask().toString()));
            netTable_->setItem(row, 3, new QTableWidgetItem(iface.hardwareAddress()));
        }
    }
}

void ConnectionsModule::refreshActiveSessions() {
    activeList_->clear();
    const auto list = transportMgr_->sessions();
    for (const auto &s : list) {
        auto *item = new QListWidgetItem(
            QStringLiteral("[%1] %2\n%3").arg(s.active ? "ON" : "...", s.displayName, s.statusText));
        item->setData(Qt::UserRole, s.id);
        activeList_->addItem(item);
    }
    disconnectBtn_->setEnabled(activeList_->count() > 0);
}

void ConnectionsModule::onConnectSerial() {
    TransportConfig cfg;
    cfg.kind = TransportKind::Serial;
    const QString portData = serialPortCombo_->currentData().toString();
    cfg.portName = portData.isEmpty() ? serialPortCombo_->currentText().trimmed() : portData;
    cfg.baudRate = serialBaudCombo_->currentText().toInt();
    if (cfg.baudRate <= 0) cfg.baudRate = 115200;
    cfg.dataBits = serialDataBitsCombo_->currentText().toInt();
    cfg.parity = serialParityCombo_->currentData().toInt();
    cfg.stopBits = serialStopBitsCombo_->currentText().toInt();
    cfg.dtr = serialDtrCheck_->isChecked();
    cfg.rts = serialRtsCheck_->isChecked();
    cfg.decoder = decoderFromCombo(serialDecoderCombo_);
    transportMgr_->startTransport(cfg);
}

void ConnectionsModule::onConnectTcp() {
    TransportConfig cfg;
    cfg.kind = static_cast<TransportKind>(tcpModeCombo_->currentData().toInt());
    cfg.host = tcpHostEdit_->text().trimmed();
    cfg.bindAddress = cfg.host;
    cfg.remotePort = static_cast<quint16>(tcpPortSpin_->value());
    cfg.localPort = static_cast<quint16>(tcpPortSpin_->value());
    cfg.decoder = decoderFromCombo(tcpDecoderCombo_);
    transportMgr_->startTransport(cfg);
}

void ConnectionsModule::onConnectUdp() {
    TransportConfig cfg;
    cfg.kind = TransportKind::Udp;
    cfg.bindAddress = udpBindEdit_->text().trimmed();
    cfg.localPort = static_cast<quint16>(udpLocalPortSpin_->value());
    cfg.host = udpRemoteHostEdit_->text().trimmed();
    cfg.remotePort = static_cast<quint16>(udpRemotePortSpin_->value());
    cfg.decoder = decoderFromCombo(udpDecoderCombo_);
    transportMgr_->startTransport(cfg);
}

void ConnectionsModule::onDisconnectSelected() {
    auto *item = activeList_->currentItem();
    if (!item && activeList_->count() > 0) {
        item = activeList_->item(0);
    }
    if (!item) return;
    transportMgr_->stopTransport(item->data(Qt::UserRole).toString());
}

void ConnectionsModule::onToggleSimulator(bool checked) {
    transportMgr_->setSimulatorEnabled(checked);
    simToggleBtn_->setText(checked ? QStringLiteral("Stop Demo Simulator")
                                   : QStringLiteral("Start Demo Simulator"));
}

} // namespace emb
