// SyncEngine between a Device on a fake transport and a fake audio backend.
#include "fake_audio_backend.hpp"
#include "fake_transport.hpp"

#include <mixeer/sync_engine.hpp>

#include <QTest>

#include <memory>

using namespace mixeer;
using Dir = AudioDirection;

namespace {

constexpr int kHoldMs = 100;

// slots: 0, 1 faders in use; 2 fader slot with nothing connected; 3 encoder
struct Rig {
    Device device;
    FakeAudioBackend audio;
    SyncEngine engine{&device, &audio};
    FakeTransport *t = nullptr;

    Rig() { engine.setHoldMs(kHoldMs); }

    bool connect()
    {
        auto owned = std::make_unique<FakeTransport>();
        t = owned.get();
        t->autoAck = true;
        device.open(std::move(owned));
        if (!QTest::qWaitFor([&] { return !t->sentOf(1).isEmpty(); }, 1000))
            return false;
        t->reply({32, t->sentOf(1).first().at(1), 1, "fake", QCborArray{0, 0, 0, 1}, 1023});
        t->reply({33, t->sentOf(2).first().at(1),
                  QCborArray{QCborArray{0, false, 1}, QCborArray{0, false, 1},
                             QCborArray{0, false, 2}, QCborArray{0, false, 1}}});
        return device.isConnected();
    }

    // values sent to `channel` with SET_VALUE, in order
    QList<int> setValues(int channel) const
    {
        QList<int> r;
        for (const auto &m : t->sentOf(3))
            if (m.at(2).toInteger() == channel)
                r.append(int(m.at(3).toInteger()));
        return r;
    }
    QList<bool> setMutes(int channel) const
    {
        QList<bool> r;
        for (const auto &m : t->sentOf(4))
            if (m.at(2).toInteger() == channel)
                r.append(m.at(3).toBool());
        return r;
    }
    // the device reports a hand / an encoder
    void moved(int channel, int value) { t->reply({64, channel, value}); }
    void muteNote(int channel, bool muted) { t->reply({65, channel, muted}); }
    // let echoes arrive and holds end
    static void settle() { QTest::qWait(kHoldMs * 2 + 50); }
};

bool near(double a, double b) { return std::abs(a - b) < 1e-6; }

}  // namespace

class TestSync : public QObject {
    Q_OBJECT

    std::unique_ptr<Rig> rig_;

private slots:
    void init() { rig_ = std::make_unique<Rig>(); }
    void cleanup() { rig_.reset(); }

    void conversion()
    {
        QVERIFY(rig_->connect());
        const SyncEngine &e = rig_->engine;
        QCOMPARE(e.toValue(0.0), 0);
        QCOMPARE(e.toValue(0.5), 512);  // 511.5 rounds up
        QCOMPARE(e.toValue(1.0), 1023);
        QCOMPARE(e.toValue(1.5), 1023);  // boosted: the fader sits at the top
        QVERIFY(near(e.toVolume(1023), 1.0));
        QCOMPARE(e.toValue(e.toVolume(337)), 337);
    }

    void bindMovesFaderToComputer()
    {
        QVERIFY(rig_->connect());
        rig_->audio.externalMute(Dir::Output, true);
        rig_->engine.setBinding(0, Dir::Output);
        QCOMPARE(rig_->setValues(0), QList<int>{512});
        QCOMPARE(rig_->setMutes(0), QList<bool>{true});
        QVERIFY(rig_->audio.volumeCalls.isEmpty());  // the computer is not touched
        QVERIFY(rig_->audio.muteCalls.isEmpty());
    }

    void connectAppliesBindings()
    {
        rig_->engine.setBindings({{0, Dir::Output}, {3, Dir::Input}});
        rig_->audio.externalVolume(Dir::Input, 0.25);
        QVERIFY(rig_->connect());
        QCOMPARE(rig_->setValues(0), QList<int>{512});
        QCOMPARE(rig_->setValues(3), QList<int>{256});
    }

    void faderSetsVolume()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(0, Dir::Output);
        rig_->moved(0, 300);
        QCOMPARE(rig_->audio.volumeCalls.size(), 1);
        QVERIFY(near(rig_->audio.volumeCalls.last().volume, 300.0 / 1023));
        Rig::settle();
        QVERIFY(near(rig_->audio.endpoint(Dir::Output).volume, 300.0 / 1023));
        QCOMPARE(rig_->setValues(0), QList<int>{512});  // only the bind; no echo back
    }

    void staleEchoesDontMoveTheFader()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(0, Dir::Output);
        rig_->audio.echoDelayMs = 30;  // the server lags behind the hand
        for (int v : {100, 200, 300, 400}) {
            rig_->moved(0, v);
            QTest::qWait(15);
        }
        Rig::settle();
        QCOMPARE(rig_->setValues(0), QList<int>{512});
        QVERIFY(near(rig_->audio.endpoint(Dir::Output).volume, 400.0 / 1023));
    }

    void computerChangeMovesFader()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(0, Dir::Output);
        rig_->audio.externalVolume(Dir::Output, 0.25);
        // sent once the bind's SET_VALUE is acknowledged
        QTRY_COMPARE(rig_->setValues(0), (QList<int>{512, 256}));
        rig_->audio.externalVolume(Dir::Output, 0.25 + 0.001);  // rounding noise: ignored
        QTest::qWait(50);
        QCOMPARE(rig_->setValues(0).size(), 2);
    }

    void computerChangeAfterHandIsFollowed()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(0, Dir::Output);
        rig_->moved(0, 300);
        Rig::settle();
        rig_->audio.externalVolume(Dir::Output, 0.8);
        QCOMPARE(rig_->setValues(0).last(), 818);
    }

    void boostedVolume()
    {
        QVERIFY(rig_->connect());
        rig_->audio.externalVolume(Dir::Output, 1.5);
        rig_->engine.setBinding(0, Dir::Output);
        QCOMPARE(rig_->setValues(0), QList<int>{1023});
        QVERIFY(rig_->audio.volumeCalls.isEmpty());  // a boost made elsewhere stays
        QVERIFY(near(rig_->audio.endpoint(Dir::Output).volume, 1.5));

        rig_->audio.externalVolume(Dir::Output, 1.4);  // still above the top
        QCOMPARE(rig_->setValues(0).size(), 1);

        rig_->moved(0, 1023);  // the fader wins: 100 %
        Rig::settle();
        QVERIFY(near(rig_->audio.endpoint(Dir::Output).volume, 1.0));
    }

    void muteFromDevice()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(3, Dir::Output);
        rig_->muteNote(3, true);  // encoder button
        QCOMPARE(rig_->audio.muteCalls.size(), 1);
        QVERIFY(rig_->audio.muteCalls.first().muted);
        Rig::settle();
        QVERIFY(rig_->audio.endpoint(Dir::Output).muted);
        QVERIFY(rig_->setMutes(3).isEmpty());  // the echo isn't sent back
    }

    void muteFromComputer()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(0, Dir::Output);
        rig_->audio.externalMute(Dir::Output, true);
        QCOMPARE(rig_->setMutes(0), QList<bool>{true});
        // the device confirms with a MUTE notification: nothing more happens
        rig_->muteNote(0, true);
        Rig::settle();
        QVERIFY(rig_->audio.muteCalls.isEmpty());
        QCOMPARE(rig_->setMutes(0).size(), 1);
    }

    void muteDuringHandMovement()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(0, Dir::Output);
        rig_->moved(0, 300);
        rig_->audio.externalMute(Dir::Output, true);  // during the hold
        QCOMPARE(rig_->setMutes(0), QList<bool>{true});
    }

    void channelsSharingATarget()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBindings({{0, Dir::Output}, {1, Dir::Output}});
        QCOMPARE(rig_->setValues(1), QList<int>{512});
        rig_->moved(0, 800);
        QCOMPARE(rig_->setValues(1).size(), 1);  // not during the hold
        Rig::settle();
        QCOMPARE(rig_->setValues(1).last(), 800);  // then it follows
        QCOMPARE(rig_->setValues(0), QList<int>{512});

        rig_->muteNote(0, true);
        QCOMPARE(rig_->setMutes(1), QList<bool>{true});
    }

    void unboundAndUnusableChannels()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(2, Dir::Output);  // nothing connected in slot 2
        QVERIFY(rig_->setValues(2).isEmpty());
        rig_->moved(1, 600);  // not bound
        QVERIFY(rig_->audio.volumeCalls.isEmpty());

        rig_->engine.setBinding(0, Dir::Output);
        rig_->engine.setBinding(0, std::nullopt);
        rig_->moved(0, 600);
        QVERIFY(rig_->audio.volumeCalls.isEmpty());
        QVERIFY(!rig_->engine.binding(0));
    }

    void newDefaultDevice()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(0, Dir::Output);
        AudioEndpoint headphones{true, "headphones", "Headphones", 0.2, false};
        rig_->audio.external(Dir::Output, headphones);
        QTRY_COMPARE(rig_->setValues(0).last(), 205);
    }

    void audioUnavailable()
    {
        QVERIFY(rig_->connect());
        rig_->audio.available = false;
        rig_->engine.setBinding(0, Dir::Output);
        QVERIFY(rig_->setValues(0).isEmpty());
        rig_->audio.available = true;
        rig_->audio.externalVolume(Dir::Output, 0.3);  // back, with an event
        QCOMPARE(rig_->setValues(0), QList<int>{307});
    }

    void calibratedFaderTakesTheVolume()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(2, Dir::Output);
        rig_->t->reply({66, 2, 1});  // slot 2 calibrated: in use now
        QCOMPARE(rig_->setValues(2), QList<int>{512});
    }

    void encoderOnInput()
    {
        QVERIFY(rig_->connect());
        rig_->engine.setBinding(3, Dir::Input);
        rig_->moved(3, 336);
        QCOMPARE(rig_->audio.volumeCalls.size(), 1);
        QCOMPARE(rig_->audio.volumeCalls.first().direction, Dir::Input);
        QVERIFY(near(rig_->audio.volumeCalls.first().volume, 336.0 / 1023));
    }
};

QTEST_GUILESS_MAIN(TestSync)
#include "tst_sync.moc"
