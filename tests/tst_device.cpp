// The device session against a scripted fake transport: handshake, request
// tracking, coalescing, notifications, disconnects.
#include "fake_transport.hpp"

#include <mixeer/device.hpp>

#include <QSignalSpy>
#include <QTest>

using namespace mixeer;

namespace {

QCborArray channel(int value, bool muted, int status) { return {value, muted, status}; }

// Opens `dev` on a fake transport and completes the handshake with a 3-slot
// layout: two faders (the second one not connected) and an encoder.
FakeTransport *connectFake(Device &dev)
{
    auto owned = std::make_unique<FakeTransport>();
    FakeTransport *t = owned.get();
    dev.open(std::move(owned));
    if (!QTest::qWaitFor([&] { return !t->sentOf(1).isEmpty(); }, 1000))
        return nullptr;
    const auto hello = t->sentOf(1).first();
    t->reply({32, hello.at(1), 1, "fake-board", QCborArray{0, 0, 1}, 1023});
    const auto get = t->sentOf(2);
    if (get.size() != 1)
        return nullptr;
    t->reply({33, get.first().at(1),
              QCborArray{channel(100, false, 1), channel(0, false, 2), channel(0, false, 1)}});
    return dev.isConnected() ? t : nullptr;
}

}  // namespace

class TestDevice : public QObject {
    Q_OBJECT
private slots:
    void handshake()
    {
        Device dev;
        QSignalSpy connected(&dev, &Device::connected);
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        QCOMPARE(connected.size(), 1);
        QCOMPARE(t->sentOf(1).first().at(2).toInteger(), 1);  // protocol version
        QCOMPARE(dev.info().board, QStringLiteral("fake-board"));
        QCOMPARE(dev.channels().size(), 3);
        QCOMPARE(dev.channels().at(0).value, 100);
    }

    void connectedBeforeChannelsReset()
    {
        // listeners of channelsReset (the sync engine) send requests at once
        Device dev;
        std::optional<bool> connectedAtReset;
        connect(&dev, &Device::channelsReset, this,
                [&] { connectedAtReset = dev.isConnected(); });
        QVERIFY(connectFake(dev));
        QCOMPARE(connectedAtReset, std::optional<bool>(true));
    }

    void handshakeRetriesHelloAndSkipsText()
    {
        Device dev;
        dev.setTimeouts({.handshakeMs = 5000, .helloRetryMs = 50, .requestMs = 2000});
        auto owned = std::make_unique<FakeTransport>();
        FakeTransport *t = owned.get();
        QSignalSpy lines(&dev, &Device::textLine);
        dev.open(std::move(owned));
        QVERIFY(QTest::qWaitFor([&] { return t->sentOf(1).size() >= 3; }, 2000));
        t->raw("ets Jun  8 2016 00:22:57\r\nmain(): This is RIOT!\n");
        QCOMPARE(lines.size(), 2);
        // a reply to the first HELLO counts as well
        t->reply({32, t->sentOf(1).first().at(1), 1, "b", QCborArray{0}, 1023});
        t->reply({33, t->sentOf(2).first().at(1), QCborArray{channel(5, false, 1)}});
        QVERIFY(dev.isConnected());
    }

    void handshakeTimesOut()
    {
        Device dev;
        dev.setTimeouts({.handshakeMs = 200, .helloRetryMs = 50, .requestMs = 2000});
        QSignalSpy disconnected(&dev, &Device::disconnected);
        dev.open(std::make_unique<FakeTransport>());
        QVERIFY(disconnected.wait(2000));
        QCOMPARE(disconnected.size(), 1);
        QVERIFY(disconnected.first().first().toString().contains("HELLO"));
        QCOMPARE(dev.state(), Device::State::Disconnected);
    }

    void rejectsOtherProtocolVersion()
    {
        Device dev;
        QSignalSpy disconnected(&dev, &Device::disconnected);
        auto owned = std::make_unique<FakeTransport>();
        FakeTransport *t = owned.get();
        dev.open(std::move(owned));
        QVERIFY(QTest::qWaitFor([&] { return !t->sentOf(1).isEmpty(); }, 1000));
        t->reply({32, t->sentOf(1).first().at(1), 2, "b", QCborArray{0}, 1023});
        QCOMPARE(disconnected.size(), 1);
        QVERIFY(disconnected.first().first().toString().contains("version 2"));
    }

    void setValueCoalesces()
    {
        Device dev;
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        dev.setValue(0, 200);
        dev.setValue(0, 300);
        dev.setValue(0, 400);
        QCOMPARE(dev.channels().at(0).value, 400);  // the cache follows at once
        auto sets = t->sentOf(3);
        QCOMPARE(sets.size(), 1);  // only one in flight
        QCOMPARE(sets.at(0).at(3).toInteger(), 200);

        t->reply({34, sets.at(0).at(1), 0});
        sets = t->sentOf(3);
        QCOMPARE(sets.size(), 2);  // then only the latest
        QCOMPARE(sets.at(1).at(2).toInteger(), 0);
        QCOMPARE(sets.at(1).at(3).toInteger(), 400);

        t->reply({34, sets.at(1).at(1), 0});
        QCOMPARE(t->sentOf(3).size(), 2);
    }

    void setValueClampsAndChecksChannel()
    {
        Device dev;
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        dev.setValue(0, 5000);
        dev.setValue(7, 10);
        const auto sets = t->sentOf(3);
        QCOMPARE(sets.size(), 1);
        QCOMPARE(sets.at(0).at(3).toInteger(), 1023);
    }

    void refusedSetRereadsState()
    {
        Device dev;
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        QSignalSpy finished(&dev, &Device::requestFinished);
        dev.setValue(1, 500);  // not connected: the device refuses
        t->reply({34, t->sentOf(3).first().at(1), 2});
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first().at(1).toString(), QStringLiteral("channel not in use"));
        const auto gets = t->sentOf(2);
        QCOMPARE(gets.size(), 2);  // handshake + reread
        t->reply({33, gets.at(1).at(1),
                  QCborArray{channel(100, false, 1), channel(0, false, 2), channel(0, false, 1)}});
        QCOMPARE(dev.channels().at(1).value, 0);
    }

    void requestTimesOut()
    {
        Device dev;
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        dev.setTimeouts({.handshakeMs = 6000, .helloRetryMs = 500, .requestMs = 100});
        QSignalSpy finished(&dev, &Device::requestFinished);
        const RequestId id = dev.forgetCalibration();
        QVERIFY(finished.wait(1000));
        QCOMPARE(finished.first().at(0).value<RequestId>(), id);
        QCOMPARE(finished.first().at(1).toString(), QStringLiteral("no reply"));
    }

    void notifications()
    {
        Device dev;
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        QSignalSpy values(&dev, &Device::valueReported);
        QSignalSpy mutes(&dev, &Device::muteReported);
        QSignalSpy statuses(&dev, &Device::statusReported);
        QSignalSpy faults(&dev, &Device::faultReported);
        QSignalSpy changed(&dev, &Device::channelChanged);

        t->reply({64, 2, 336});
        t->reply({65, 2, true});
        t->reply({66, 1, 1});
        t->reply({67, true});
        t->reply({64, 9, 1});   // no such channel: ignored
        t->reply({90, 1, 2});   // unknown notification: ignored

        QCOMPARE(values.size(), 1);
        QCOMPARE(values.first().at(1).toInt(), 336);
        QCOMPARE(mutes.size(), 1);
        QCOMPARE(statuses.size(), 1);
        QCOMPARE(faults.size(), 1);
        QCOMPARE(changed.size(), 3);
        QCOMPARE(dev.channels().at(2), (ChannelState{336, true, ChannelStatus::InUse}));
        QCOMPARE(dev.channels().at(1).status, ChannelStatus::InUse);
    }

    void handMovementDropsQueuedValue()
    {
        Device dev;
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        dev.setValue(0, 200);
        dev.setValue(0, 300);    // queued
        t->reply({64, 0, 700});  // a hand grabs the fader
        t->reply({34, t->sentOf(3).first().at(1), 0});
        QCOMPARE(t->sentOf(3).size(), 1);  // 300 is not sent any more
        QCOMPARE(dev.channels().at(0).value, 700);
    }

    void unplugFailsPendingRequests()
    {
        Device dev;
        FakeTransport *t = connectFake(dev);
        QVERIFY(t);
        QSignalSpy finished(&dev, &Device::requestFinished);
        QSignalSpy disconnected(&dev, &Device::disconnected);
        dev.calibrate(std::nullopt);
        QCOMPARE(t->sentOf(5).first().at(2).isNull(), true);
        t->unplug();
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first().at(1).toString(), QStringLiteral("disconnected"));
        QCOMPARE(disconnected.size(), 1);
        QCOMPARE(disconnected.first().first().toString(), QStringLiteral("unplugged"));
        QCOMPARE(dev.state(), Device::State::Disconnected);
    }

    void closeReportsEmptyReason()
    {
        Device dev;
        QVERIFY(connectFake(dev));
        QSignalSpy disconnected(&dev, &Device::disconnected);
        dev.close();
        QCOMPARE(disconnected.size(), 1);
        QVERIFY(disconnected.first().first().toString().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDevice)
#include "tst_device.moc"
