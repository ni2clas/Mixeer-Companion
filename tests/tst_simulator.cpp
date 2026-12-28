// End to end against the firmware's native64 simulator, the same checks as
// the firmware repository's tools/protocol/tests/test_sim.py. Skipped when
// the simulator is not built.
//
// The default simulator layout: fader slots 0..5 (4 and 5 empty), encoders 6, 7.
#include <mixeer/device.hpp>
#include <mixeer/process_transport.hpp>

#include <QFileInfo>
#include <QSignalSpy>
#include <QTest>

using namespace mixeer;

class TestSimulator : public QObject {
    Q_OBJECT

    Device dev_;

    // Waits for request `id` to finish; returns its error ("" = ok).
    QString wait(RequestId id)
    {
        QString error = QStringLiteral("timeout");
        bool done = false;
        auto c = connect(&dev_, &Device::requestFinished, this,
                         [&](RequestId r, const QString &e) {
                             if (r == id) {
                                 error = e;
                                 done = true;
                             }
                         });
        (void)QTest::qWaitFor([&] { return done; }, 3000);
        disconnect(c);
        return error;
    }

private slots:
    void initTestCase()
    {
        const QString elf = qEnvironmentVariable("MIXEER_SIM_ELF", QStringLiteral(MIXEER_SIM_ELF));
        if (!QFileInfo(elf).isExecutable())
            QSKIP(qPrintable(QStringLiteral("simulator not built: %1").arg(elf)));

        QSignalSpy connected(&dev_, &Device::connected);
        dev_.open(std::make_unique<ProcessTransport>(elf));
        QVERIFY2(connected.wait(10000), "no session with the simulator");

        const QList<ChannelKind> expected = {ChannelKind::Fader,   ChannelKind::Fader,
                                             ChannelKind::Fader,   ChannelKind::Fader,
                                             ChannelKind::Fader,   ChannelKind::Fader,
                                             ChannelKind::Encoder, ChannelKind::Encoder};
        QVERIFY2(dev_.info().kinds == expected,
                 "the native64 build doesn't have the default layout: "
                 "make -C firmware BOARD=native64 clean all");

        // first boot: the simulator calibrates; wait until no slot is left
        const bool calibrated = QTest::qWaitFor([&] {
            for (const auto &c : dev_.channels())
                if (c.status == ChannelStatus::NotCalibrated)
                    return false;
            return true;
        }, 30000);
        QVERIFY2(calibrated, "calibration did not finish");
    }

    void cleanupTestCase() { dev_.close(); }

    void info()
    {
        QCOMPARE(dev_.info().version, 1);
        QCOMPARE(dev_.info().board, QStringLiteral("native64"));
        QCOMPARE(dev_.info().maxValue, 1023);
    }

    void stateAfterCalibration()
    {
        QSignalSpy reset(&dev_, &Device::channelsReset);
        QCOMPARE(wait(dev_.refreshState()), QString());
        QCOMPARE(reset.size(), 1);
        QList<ChannelStatus> statuses;
        for (const auto &c : dev_.channels())
            statuses.append(c.status);
        using S = ChannelStatus;
        QCOMPARE(statuses, (QList<S>{S::InUse, S::InUse, S::InUse, S::InUse, S::NotConnected,
                                     S::NotConnected, S::InUse, S::InUse}));
    }

    void setFader()
    {
        QSignalSpy finished(&dev_, &Device::requestFinished);
        dev_.setValue(0, 700);
        QVERIFY(finished.wait(2000));
        QCOMPARE(finished.first().at(1).toString(), QString());
        QTest::qWait(1500);  // the motor moves there
        QCOMPARE(wait(dev_.refreshState()), QString());
        QVERIFY2(qAbs(dev_.channels().at(0).value - 700) <= 10,
                 qPrintable(QString::number(dev_.channels().at(0).value)));
    }

    void setRefused()
    {
        QSignalSpy finished(&dev_, &Device::requestFinished);
        dev_.setValue(4, 100);  // nothing connected
        QVERIFY(finished.wait(2000));
        QCOMPARE(finished.first().at(1).toString(), QStringLiteral("channel not in use"));
        QCOMPARE(wait(dev_.calibrate(6)), QStringLiteral("channel not in use"));  // encoder
    }

    void encoderTurnAndPress()
    {
        QSignalSpy setDone(&dev_, &Device::requestFinished);
        dev_.setValue(6, 100);
        QVERIFY(setDone.wait(2000));

        QSignalSpy values(&dev_, &Device::valueReported);
        dev_.sendShellLine(QStringLiteral("sim turn 6 3"));
        QVERIFY(QTest::qWaitFor([&] { return !values.isEmpty(); }, 2000));
        QTest::qWait(200);
        QCOMPARE(values.last().at(0).toInt(), 6);
        QVERIFY(values.last().at(1).toInt() > 100);  // 16 per detent, 64 when spun fast

        QSignalSpy mutes(&dev_, &Device::muteReported);
        dev_.sendShellLine(QStringLiteral("sim press 6"));
        QVERIFY(mutes.wait(2000));
        QCOMPARE(mutes.first().at(1).toBool(), true);
        QVERIFY(dev_.channels().at(6).muted);

        dev_.setMute(6, false);
        QTest::qWait(300);
        QCOMPARE(wait(dev_.refreshState()), QString());
        QVERIFY(!dev_.channels().at(6).muted);
    }

    void faderMovedByHand()
    {
        QSignalSpy values(&dev_, &Device::valueReported);
        dev_.sendShellLine(QStringLiteral("sim move 1 300"));
        QVERIFY(QTest::qWaitFor([&] {
            return !values.isEmpty() && values.last().at(0).toInt() == 1
                   && qAbs(values.last().at(1).toInt() - 300) <= 10;
        }, 3000));
    }
};

QTEST_GUILESS_MAIN(TestSimulator)
#include "tst_simulator.moc"
