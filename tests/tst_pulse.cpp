// PulseBackend against a private PulseAudio daemon with null devices, started
// for the test in a temporary directory: the user's own sound server and
// volumes are never touched. Skipped when `pulseaudio` is not installed.
#include "pulse_test_server.hpp"

#include <mixeer/pulse_backend.hpp>

#include <QSignalSpy>
#include <QTest>

#include <functional>
#include <memory>

using namespace mixeer;
using Dir = AudioDirection;

class TestPulse : public QObject {
    Q_OBJECT

    PulseTestServer pulse_;
    std::unique_ptr<PulseBackend> backend_;

    bool startDaemon() { return pulse_.start(); }
    void stopDaemon() { pulse_.stop(); }
    QString pactl(const QStringList &args) { return pulse_.pactl(args); }

    // Waits until `pred` holds for the backend's state.
    bool waitFor(const std::function<bool()> &pred, int ms = 3000)
    {
        return QTest::qWaitFor(pred, ms);
    }

    static bool near(double a, double b) { return std::abs(a - b) < 0.005; }

private slots:
    void initTestCase()
    {
        if (!pulse_.installed())
            QSKIP("pulseaudio / pactl not installed (they are in the nix-shell)");
        QVERIFY2(startDaemon(), "the test's PulseAudio daemon did not start");

        backend_ = std::make_unique<PulseBackend>(pulse_.server());
        backend_->setReconnectInterval(200);
        QVERIFY(waitFor([&] {
            return backend_->isAvailable() && backend_->endpoint(Dir::Output).present
                   && backend_->endpoint(Dir::Input).present;
        }, 5000));
    }

    void cleanupTestCase()
    {
        backend_.reset();
        stopDaemon();
    }

    void defaults()
    {
        const AudioEndpoint out = backend_->endpoint(Dir::Output);
        QCOMPARE(out.id, QStringLiteral("out_a"));
        QCOMPARE(out.description, QStringLiteral("OutA"));
        QVERIFY(!out.muted);
        const AudioEndpoint in = backend_->endpoint(Dir::Input);
        QCOMPARE(in.id, QStringLiteral("in_a"));
        QCOMPARE(in.description, QStringLiteral("InA"));
    }

    void setVolume()
    {
        QSignalSpy changed(backend_.get(), &AudioBackend::endpointChanged);
        backend_->setVolume(Dir::Output, 0.25);
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 0.25); }));
        QVERIFY(!changed.isEmpty());
        QCOMPARE(changed.first().first().value<Dir>(), Dir::Output);
        QVERIFY2(pactl({"get-sink-volume", "out_a"}).contains("25%"),
                 qPrintable(pactl({"get-sink-volume", "out_a"})));
    }

    void setVolumeClamps()
    {
        backend_->setVolume(Dir::Output, 1.7);
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 1.0); }));
        backend_->setVolume(Dir::Output, -1.0);
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 0.0); }));
    }

    void seesExternalChanges()
    {
        pactl({"set-sink-volume", "out_a", "40%"});
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 0.40); }));
        pactl({"set-sink-mute", "out_a", "1"});
        QVERIFY(waitFor([&] { return backend_->endpoint(Dir::Output).muted; }));
        pactl({"set-sink-mute", "out_a", "0"});
        QVERIFY(waitFor([&] { return !backend_->endpoint(Dir::Output).muted; }));
    }

    void otherSinksDontMatter()
    {
        QSignalSpy changed(backend_.get(), &AudioBackend::endpointChanged);
        pactl({"set-sink-volume", "out_b", "10%"});
        QTest::qWait(300);
        QVERIFY(changed.isEmpty());
        QVERIFY(near(backend_->endpoint(Dir::Output).volume, 0.40));
    }

    void setMute()
    {
        backend_->setMuted(Dir::Output, true);
        QVERIFY(waitFor([&] { return backend_->endpoint(Dir::Output).muted; }));
        QVERIFY(pactl({"get-sink-mute", "out_a"}).contains("yes"));
        backend_->setMuted(Dir::Output, false);
        QVERIFY(waitFor([&] { return !backend_->endpoint(Dir::Output).muted; }));
    }

    void keepsBalance()
    {
        pactl({"set-sink-volume", "out_a", "50%", "25%"});
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 0.50); }));
        backend_->setVolume(Dir::Output, 0.80);
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 0.80); }));
        const QString v = pactl({"get-sink-volume", "out_a"});
        QVERIFY2(v.contains("80%") && v.contains("40%"), qPrintable(v));
    }

    void coalescesBursts()
    {
        // like a fader being dragged: only the last value has to arrive
        for (int i = 0; i <= 100; ++i)
            backend_->setVolume(Dir::Output, i / 200.0);
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 0.5); }));
        QTest::qWait(200);
        QVERIFY(near(backend_->endpoint(Dir::Output).volume, 0.5));
    }

    void input()
    {
        backend_->setVolume(Dir::Input, 0.6);
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Input).volume, 0.6); }));
        QVERIFY(pactl({"get-source-volume", "in_a"}).contains("60%"));
        backend_->setMuted(Dir::Input, true);
        QVERIFY(waitFor([&] { return backend_->endpoint(Dir::Input).muted; }));
        backend_->setMuted(Dir::Input, false);
        QVERIFY(waitFor([&] { return !backend_->endpoint(Dir::Input).muted; }));
    }

    void followsDefaultDevice()
    {
        pactl({"set-default-sink", "out_b"});
        QVERIFY(waitFor([&] { return backend_->endpoint(Dir::Output).id == "out_b"; }));
        QVERIFY(near(backend_->endpoint(Dir::Output).volume, 0.10));  // set in otherSinksDontMatter
        backend_->setVolume(Dir::Output, 0.33);
        QVERIFY(waitFor([&] { return near(backend_->endpoint(Dir::Output).volume, 0.33); }));
        QVERIFY(pactl({"get-sink-volume", "out_b"}).contains("33%"));
        pactl({"set-default-sink", "out_a"});
        QVERIFY(waitFor([&] { return backend_->endpoint(Dir::Output).id == "out_a"; }));
    }

    void reconnectsAfterServerRestart()
    {
        QSignalSpy available(backend_.get(), &AudioBackend::availableChanged);
        stopDaemon();
        QVERIFY(waitFor([&] { return !backend_->isAvailable(); }));
        QVERIFY(!backend_->endpoint(Dir::Output).present);
        backend_->setVolume(Dir::Output, 0.5);  // ignored while gone

        QVERIFY(startDaemon());
        QVERIFY(waitFor([&] {
            return backend_->isAvailable() && backend_->endpoint(Dir::Output).present;
        }, 5000));
        QCOMPARE(backend_->endpoint(Dir::Output).id, QStringLiteral("out_a"));
        QCOMPARE(available.size(), 2);  // false, then true
    }
};

QTEST_GUILESS_MAIN(TestPulse)
#include "tst_pulse.moc"
