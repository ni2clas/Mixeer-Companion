#include "mixeer/serial_transport.hpp"

#include <QTimer>

namespace mixeer {

SerialTransport::SerialTransport(QString portName, Dtr dtr, QObject *parent)
    : Transport(parent), portName_(std::move(portName)), dtr_(dtr)
{
    connect(&port_, &QSerialPort::readyRead, this, [this] { emit dataReceived(port_.readAll()); });
    connect(&port_, &QSerialPort::errorOccurred, this, &SerialTransport::onError);
}

SerialTransport::~SerialTransport()
{
    port_.disconnect(this);
    port_.close();
}

bool SerialTransport::isUartBridge(const QSerialPortInfo &port)
{
    if (!port.hasVendorIdentifier())
        return false;
    switch (port.vendorIdentifier()) {
    case 0x10C4:  // Silicon Labs CP210x
    case 0x1A86:  // WCH CH34x
    case 0x0403:  // FTDI
        return true;
    default:
        return false;
    }
}

void SerialTransport::open()
{
    if (port_.isOpen())
        return;
    port_.setPortName(portName_);
    port_.setBaudRate(QSerialPort::Baud115200);
    port_.setDataBits(QSerialPort::Data8);
    port_.setParity(QSerialPort::NoParity);
    port_.setStopBits(QSerialPort::OneStop);
    port_.setFlowControl(QSerialPort::NoFlowControl);

    if (!port_.open(QIODevice::ReadWrite)) {
        const QString reason = port_.errorString();
        // emitted later, so that callers see the same order as on success
        QTimer::singleShot(0, this, [this, reason] { emit closed(reason); });
        return;
    }

    bool dtr = true;
    if (dtr_ == Dtr::Deasserted)
        dtr = false;
    else if (dtr_ == Dtr::Auto)
        dtr = !isUartBridge(QSerialPortInfo(port_));
    // Opening a tty on Linux raises DTR and RTS, which may already have reset
    // an ESP32 DevKit; the device session retries HELLO while it boots.
    port_.setRequestToSend(false);
    port_.setDataTerminalReady(dtr);

    QTimer::singleShot(0, this, [this] {
        if (port_.isOpen())
            emit opened();
    });
}

void SerialTransport::close()
{
    if (!port_.isOpen())
        return;
    port_.close();
    emit closed({});
}

bool SerialTransport::isOpen() const { return port_.isOpen(); }

void SerialTransport::write(const QByteArray &data)
{
    if (port_.isOpen())
        port_.write(data);
}

void SerialTransport::onError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError || !port_.isOpen())
        return;
    // ResourceError: the device was unplugged. The rest leave the port
    // unusable too, except timeouts, which don't happen with readyRead.
    if (error == QSerialPort::TimeoutError)
        return;
    const QString reason = port_.errorString();
    port_.close();
    emit closed(reason);
}

}  // namespace mixeer
