// A transport the test drives: it records the requests the host sends and
// injects device messages.
#pragma once

#include <mixeer/framing.hpp>
#include <mixeer/transport.hpp>

#include <QCborArray>
#include <QCborValue>
#include <QTimer>

class FakeTransport final : public mixeer::Transport {
    Q_OBJECT
public:
    using Transport::Transport;

    void open() override
    {
        open_ = true;
        QTimer::singleShot(0, this, &Transport::opened);
    }
    void close() override
    {
        if (!open_)
            return;
        open_ = false;
        emit closed({});
    }
    bool isOpen() const override { return open_; }
    QString name() const override { return QStringLiteral("fake"); }

    void write(const QByteArray &data) override
    {
        const auto out = reader_.feed(data);
        for (const QByteArray &m : out.messages) {
            const QCborArray msg = QCborValue::fromCbor(m).toArray();
            sent.append(msg);
            // SET_VALUE, SET_MUTE, CALIBRATE, FORGET_CALIBRATION
            const qint64 type = msg.at(0).toInteger();
            if (autoAck && type >= 3 && type <= 6) {
                const QCborValue id = msg.at(1);
                QTimer::singleShot(0, this, [this, id] { reply({34, id, 0}); });
            }
        }
        for (const QString &l : out.lines)
            shellLines.append(l);
    }

    // --- test side ---
    void reply(const QCborArray &msg) { emit dataReceived(mixeer::encodeFrame(msg.toCborValue().toCbor())); }
    void raw(const QByteArray &bytes) { emit dataReceived(bytes); }
    void unplug()
    {
        open_ = false;
        emit closed(QStringLiteral("unplugged"));
    }
    // requests of `type` sent so far
    QList<QCborArray> sentOf(int type) const
    {
        QList<QCborArray> r;
        for (const auto &m : sent)
            if (m.at(0).toInteger() == type)
                r.append(m);
        return r;
    }

    QList<QCborArray> sent;
    QList<QString> shellLines;
    // answer every SET_VALUE / SET_MUTE / ... with "done", one event loop turn later
    bool autoAck = false;

private:
    bool open_ = false;
    mixeer::FrameReader reader_;
};
