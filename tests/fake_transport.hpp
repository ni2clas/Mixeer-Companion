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
        for (const QByteArray &m : out.messages)
            sent.append(QCborValue::fromCbor(m).toArray());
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

private:
    bool open_ = false;
    mixeer::FrameReader reader_;
};
