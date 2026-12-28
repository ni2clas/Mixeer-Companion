// End to end: the firmware's native64 simulator, a private PulseAudio daemon
// and the SyncEngine between them. Skipped when either is missing.
//
// Simulator layout: faders 0..3, empty fader slots 4, 5, encoders 6, 7.
#include "pulse_test_server.hpp"

#include <mixeer/device.hpp>
#include <mixeer/process_transport.hpp>
#include <mixeer/pulse_backend.hpp>
#include <mixeer/sync_engine.hpp>

#include <QFileInfo>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace mixeer;
using Dir = AudioDirection;

class TestSyncE2E : public QObject {
    Q_OBJECT

    PulseTestServer pulse_;
    std::unique_ptr<Device> device_;
    std::unique_ptr<PulseBackend> audio_;
    std::unique_ptr<SyncEngine> sync_;

    // the fader's position as the device reports it now
    int position(int channel)
    {
        QSignalSpy reset(device_.get(), &Device::channelsReset);
        device_->refreshState();
        if (!reset.wait(2000))
            return -1;
        return device_->channels().at(channel).value;
    }

    // the volume pactl reports for a sink, in percent of the first channel
    int percent(const QString &sink)
    {
        static const QRegularExpression re(QStringLiteral("(\\d+)%"));
        const auto m = re.match(pulse_.pactl({"get-sink-volume", sink}));
        return m.hasMatch() ? m.captured(1).toInt() : -1;
    }

private slots:
    void initTestCase()
    {
        const QString elf = qEnvironmentVariable("MIXEER_SIM_ELF", QStringLiteral(MIXEER_SIM_ELF));
        if (!QFileInfo(elf).isExecutable())
            QSKIP(qPrintable(QStringLiteral("simulator not built: %1").arg(elf)));
        if (!pulse_.installed())
            QSKIP("pulseaudio / pactl not installed (they are in the nix-shell)");
        QVERIFY2(pulse_.start(), "the test's PulseAudio daemon did not start");
        pulse_.pactl({"set-sink-volume", "out_a", "30%"});

        audio_ = std::make_unique<PulseBackend>(pulse_.server());
        QVERIFY(QTest::qWaitFor([&] {
            return audio_->isAvailable() && audio_->endpoint(Dir::Output).present;
        }, 5000));

        device_ = std::make_unique<Device>();
        if (qEnvironmentVariableIsSet("E2E_DEBUG")) {
            connect(device_.get(), &Device::textLine, this, [](const QString &l) { qInfo() << "text:" << l; });
            connect(device_.get(), &Device::valueReported, this, [](int c, int v) { qInfo() << "value" << c << v; });
        }
        sync_ = std::make_unique<SyncEngine>(device_.get(), audio_.get());
        QSignalSpy connected(device_.get(), &Device::connected);
        device_->open(std::make_unique<ProcessTransport>(elf));
        QVERIFY2(connected.wait(10000), "no session with the simulator");
        const bool calibrated = QTest::qWaitFor([&] {
            for (const auto &c : device_->channels())
                if (c.status == ChannelStatus::NotCalibrated)
                    return false;
            return true;
        }, 30000);
        QVERIFY2(calibrated, "calibration did not finish");
    }

    void cleanupTestCase()
    {
        sync_.reset();
        if (device_)
            device_->close();
        device_.reset();
        audio_.reset();
        pulse_.stop();
    }

    void bindMovesFaderToTheVolume()
    {
        sync_->setBinding(0, Dir::Output);
        QTest::qWait(1500);  // the motor travels
        QVERIFY2(std::abs(position(0) - 307) <= 10, qPrintable(QString::number(position(0))));
        QCOMPARE(percent("out_a"), 30);  // the computer is not touched
    }

    void handOnFaderSetsVolume()
    {
        // touch first, like a real hand: a bare `sim move` during a seek is
        // driven back by the motor without being reported
        device_->sendShellLine(QStringLiteral("sim touch 0 1"));
        device_->sendShellLine(QStringLiteral("sim move 0 800"));
        QTest::qWait(100);
        device_->sendShellLine(QStringLiteral("sim touch 0 0"));
        QVERIFY(QTest::qWaitFor([&] { return std::abs(percent("out_a") - 78) <= 1; }, 3000));
        QTest::qWait(1000);  // hold over, echoes in: the fader must stay
        QVERIFY2(std::abs(position(0) - 800) <= 10, qPrintable(QString::number(position(0))));
        QVERIFY(std::abs(percent("out_a") - 78) <= 1);
    }

    void volumeChangeMovesFader()
    {
        pulse_.pactl({"set-sink-volume", "out_a", "50%"});
        QTest::qWait(1500);
        QVERIFY2(std::abs(position(0) - 512) <= 10, qPrintable(QString::number(position(0))));
    }

    void computerMuteMutesChannel()
    {
        pulse_.pactl({"set-sink-mute", "out_a", "1"});
        QVERIFY(QTest::qWaitFor([&] { return device_->channels().at(0).muted; }, 2000));
        pulse_.pactl({"set-sink-mute", "out_a", "0"});
        QVERIFY(QTest::qWaitFor([&] { return !device_->channels().at(0).muted; }, 2000));
    }

    void encoderOnInput()
    {
        sync_->setBinding(6, Dir::Input);
        QTest::qWait(300);
        const int before = position(6);  // the input's 100 %: the top
        QCOMPARE(before, 1023);
        device_->sendShellLine(QStringLiteral("sim turn 6 -2"));
        QVERIFY(QTest::qWaitFor([&] { return device_->channels().at(6).value < before; }, 2000));
        QTest::qWait(600);
        const int value = position(6);
        QVERIFY(std::abs(audio_->endpoint(Dir::Input).volume - sync_->toVolume(value)) < 0.005);

        device_->sendShellLine(QStringLiteral("sim press 6"));
        QVERIFY(QTest::qWaitFor([&] { return audio_->endpoint(Dir::Input).muted; }, 2000));
        QVERIFY(pulse_.pactl({"get-source-mute", "in_a"}).contains("yes"));
    }
};

QTEST_GUILESS_MAIN(TestSyncE2E)
#include "tst_sync_e2e.moc"
