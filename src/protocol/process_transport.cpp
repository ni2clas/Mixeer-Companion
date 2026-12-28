#include "mixeer/process_transport.hpp"

#ifdef Q_OS_UNIX
#include <csignal>
#include <unistd.h>
#endif

namespace mixeer {

ProcessTransport::ProcessTransport(QString program, QStringList arguments, QObject *parent)
    : Transport(parent), program_(std::move(program)), arguments_(std::move(arguments))
{
    process_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
#ifdef Q_OS_UNIX
    // Own process group: RIOT native forks a second process, which killing
    // the first one alone leaves running.
    process_.setChildProcessModifier([] { ::setsid(); });
#endif

    connect(&process_, &QProcess::started, this, [this] {
        group_ = process_.processId();
        emit opened();
    });
    connect(&process_, &QProcess::readyReadStandardOutput, this,
            [this] { emit dataReceived(process_.readAllStandardOutput()); });
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            emit closed(process_.errorString());
    });
    connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (closing_)
            return;
        kill();
        emit closed(QStringLiteral("simulator exited (%1)").arg(code));
    });
}

ProcessTransport::~ProcessTransport()
{
    process_.disconnect(this);
    kill();
}

void ProcessTransport::open()
{
    if (process_.state() != QProcess::NotRunning)
        return;
    closing_ = false;
    process_.start(program_, arguments_);
}

void ProcessTransport::close()
{
    if (process_.state() == QProcess::NotRunning)
        return;
    closing_ = true;
    kill();
    emit closed({});
}

bool ProcessTransport::isOpen() const { return process_.state() == QProcess::Running; }

void ProcessTransport::write(const QByteArray &data)
{
    if (isOpen())
        process_.write(data);
}

void ProcessTransport::kill()
{
#ifdef Q_OS_UNIX
    // the whole group, also after the first process exited by itself;
    // native ignores SIGTERM
    if (group_ > 0)
        ::kill(-pid_t(group_), SIGKILL);
    group_ = 0;
#endif
    if (process_.state() == QProcess::NotRunning)
        return;
    process_.kill();
    process_.waitForFinished(2000);
}

}  // namespace mixeer
