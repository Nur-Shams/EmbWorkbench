#include "transports/SerialTransport.h"

namespace emb {

SerialTransport::SerialTransport(QObject *parent) : ITransport(parent) {}

SerialTransport::~SerialTransport() {
    closeTransport();
}

bool SerialTransport::isOpen() const {
    return port_ && port_->isOpen();
}

void SerialTransport::openTransport(const TransportConfig &config) {
    closeTransport();

    port_ = new QSerialPort(this);
    portName_ = config.portName;
    port_->setPortName(config.portName);
    port_->setBaudRate(config.baudRate);

    switch (config.dataBits) {
    case 5: port_->setDataBits(QSerialPort::Data5); break;
    case 6: port_->setDataBits(QSerialPort::Data6); break;
    case 7: port_->setDataBits(QSerialPort::Data7); break;
    default: port_->setDataBits(QSerialPort::Data8); break;
    }

    switch (config.parity) {
    case 2: port_->setParity(QSerialPort::EvenParity); break;
    case 3: port_->setParity(QSerialPort::OddParity); break;
    default: port_->setParity(QSerialPort::NoParity); break;
    }

    switch (config.stopBits) {
    case 2: port_->setStopBits(QSerialPort::TwoStop); break;
    default: port_->setStopBits(QSerialPort::OneStop); break;
    }

    switch (config.flowControl) {
    case 1: port_->setFlowControl(QSerialPort::HardwareControl); break;
    case 2: port_->setFlowControl(QSerialPort::SoftwareControl); break;
    default: port_->setFlowControl(QSerialPort::NoFlowControl); break;
    }

    connect(port_, &QSerialPort::readyRead, this, &SerialTransport::handleReadyRead);
    connect(port_, &QSerialPort::errorOccurred, this, &SerialTransport::handleError);

    if (!port_->open(QIODevice::ReadWrite)) {
        const QString err = port_->errorString();
        delete port_;
        port_ = nullptr;
        emit errorOccurred(QStringLiteral("Serial open failed (%1): %2").arg(config.portName, err));
        return;
    }

    port_->setDataTerminalReady(config.dtr);
    port_->setRequestToSend(config.rts);
    emit opened(QStringLiteral("Serial %1 @ %2").arg(config.portName).arg(config.baudRate));
}

void SerialTransport::closeTransport() {
    if (port_) {
        if (port_->isOpen()) {
            port_->close();
        }
        port_->deleteLater();
        port_ = nullptr;
        emit closed();
    }
}

void SerialTransport::sendBytes(const QByteArray &data) {
    if (!port_ || !port_->isOpen() || data.isEmpty()) return;
    const qint64 written = port_->write(data);
    if (written > 0) {
        emit bytesSent(written);
    }
}

void SerialTransport::handleReadyRead() {
    if (!port_) return;
    const QByteArray data = port_->readAll();
    if (!data.isEmpty()) {
        emit bytesReceived(data, portName_);
    }
}

void SerialTransport::handleError(QSerialPort::SerialPortError error) {
    if (error == QSerialPort::NoError || !port_) return;
    emit errorOccurred(QStringLiteral("Serial error (%1): %2").arg(portName_, port_->errorString()));
}

} // namespace emb
