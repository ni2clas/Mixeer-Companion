// A private PulseAudio daemon with null devices, in a temporary directory,
// for tests: the user's own sound server and volumes are never touched.
//
// Devices: sinks out_a ("OutA", default) and out_b ("OutB"), source in_a
// ("InA", default).
#pragma once

#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

class PulseTestServer {
public:
    // False when pulseaudio / pactl are not installed: QSKIP then.
    bool installed()
    {
        pulseaudio_ = QStandardPaths::findExecutable(QStringLiteral("pulseaudio"));
        pactl_ = QStandardPaths::findExecutable(QStringLiteral("pactl"));
        return !pulseaudio_.isEmpty() && !pactl_.isEmpty();
    }

    QString server() const { return QStringLiteral("unix:") + socket(); }

    bool start()
    {
        if (!dir_.isValid())
            return false;
        QFile script(dir_.filePath(QStringLiteral("test.pa")));
        if (!script.open(QIODevice::WriteOnly))
            return false;
        script.write(QStringLiteral(
            "load-module module-native-protocol-unix socket=%1 auth-anonymous=1\n"
            "load-module module-null-sink sink_name=out_a sink_properties=device.description=OutA\n"
            "load-module module-null-sink sink_name=out_b sink_properties=device.description=OutB\n"
            "load-module module-null-source source_name=in_a description=InA\n"
            "set-default-sink out_a\n"
            "set-default-source in_a\n")
                         .arg(socket())
                         .toUtf8());
        script.close();

        daemon_ = std::make_unique<QProcess>();
        daemon_->setProcessEnvironment(env());
        daemon_->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        daemon_->start(pulseaudio_,
                       {"-n", "-F", script.fileName(), "--daemonize=no", "--exit-idle-time=-1",
                        "--use-pid-file=no", "--system=no", "--log-level=error"});
        if (!daemon_->waitForStarted(5000))
            return false;
        return QTest::qWaitFor([&] { return QFile::exists(socket()); }, 10000);
    }

    void stop()
    {
        if (!daemon_)
            return;
        daemon_->kill();
        daemon_->waitForFinished(5000);
        daemon_.reset();
        QFile::remove(socket());
    }

    ~PulseTestServer() { stop(); }

    QString pactl(const QStringList &args) const
    {
        QProcess p;
        p.setProcessEnvironment(env());
        p.start(pactl_, QStringList{"-s", server()} + args);
        p.waitForFinished(5000);
        return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    }

private:
    QString socket() const { return dir_.filePath(QStringLiteral("native")); }

    QProcessEnvironment env() const
    {
        // keep the daemon and pactl away from the user's session
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert(QStringLiteral("HOME"), dir_.path());
        e.insert(QStringLiteral("XDG_RUNTIME_DIR"), dir_.filePath(QStringLiteral("run")));
        e.insert(QStringLiteral("XDG_CONFIG_HOME"), dir_.filePath(QStringLiteral("config")));
        e.insert(QStringLiteral("XDG_STATE_HOME"), dir_.filePath(QStringLiteral("state")));
        e.insert(QStringLiteral("PULSE_SERVER"), server());
        e.remove(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
        return e;
    }

    QTemporaryDir dir_;
    QString pulseaudio_, pactl_;
    std::unique_ptr<QProcess> daemon_;
};
