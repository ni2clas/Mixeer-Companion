#pragma once

#include "mixeer/transport.hpp"

#include <QSerialPort>
#include <QSerialPortInfo>

namespace mixeer {

// USB serial: 115200 8N1, no flow control (docs/protocol.md, "Transport").
class SerialTransport final : public Transport {
    Q_OBJECT
public:
    enum class Dtr {
        // Deasserted on USB-UART bridges (their DTR/RTS reset ESP32
        // DevKits), asserted on native USB CDC ACM (which only sends while
        // DTR is asserted).
        Auto,
        Asserted,
        Deasserted,
    };

    explicit SerialTransport(QString portName, Dtr dtr = Dtr::Auto, QObject *parent = nullptr);
    ~SerialTransport() override;

    void open() override;
    void close() override;
    bool isOpen() const override;
    void write(const QByteArray &data) override;
    QString name() const override { return portName_; }

    // CP210x, CH34x and FTDI bridges, by USB vendor id.
    static bool isUartBridge(const QSerialPortInfo &port);

private:
    void onError(QSerialPort::SerialPortError error);

    QString portName_;
    Dtr dtr_;
    QSerialPort port_;
};

}  // namespace mixeer
