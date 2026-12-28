// A byte stream to a Mixeer device. Packet transports (BLE, UDP) will carry
// messages without the framing and get an interface of their own.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

namespace mixeer {

class Transport : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    // Asynchronous: emits opened() or closed(error).
    virtual void open() = 0;
    // Emits closed() with an empty reason if the transport was open.
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual void write(const QByteArray &data) = 0;
    // For the UI and the log, e.g. "/dev/ttyUSB0" or "simulator".
    virtual QString name() const = 0;

signals:
    void opened();
    void dataReceived(const QByteArray &data);
    // `reason` is empty for a close() the host asked for.
    void closed(const QString &reason);
};

}  // namespace mixeer
