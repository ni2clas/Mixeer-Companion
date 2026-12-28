#include "audio_endpoint_controller.hpp"
#include "device_controller.hpp"

#ifdef MIXEER_HAVE_PULSE
#include <mixeer/pulse_backend.hpp>
#endif

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#ifdef Q_OS_UNIX
#include <QSocketNotifier>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

namespace {
int signalPipe[2] = {-1, -1};

// SIGINT / SIGTERM / SIGHUP end the event loop, so that destructors run: the
// simulator transport kills its process group there.
void quitOnSignals(QCoreApplication &app)
{
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, signalPipe) != 0)
        return;
    auto *notifier = new QSocketNotifier(signalPipe[1], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [] {
        char c;
        [[maybe_unused]] const auto n = ::read(signalPipe[1], &c, 1);
        QCoreApplication::quit();
    });
    struct sigaction sa = {};
    sa.sa_handler = [](int) {
        const char c = 1;
        [[maybe_unused]] const auto n = ::write(signalPipe[0], &c, 1);
    };
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    for (int sig : {SIGINT, SIGTERM, SIGHUP})
        ::sigaction(sig, &sa, nullptr);
}
}  // namespace
#endif

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("mixeer-companion"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Mixeer Companion"));
    QGuiApplication::setOrganizationName(QStringLiteral("Mixeer"));
    QGuiApplication::setApplicationVersion(QStringLiteral(MIXEER_VERSION));

    QCommandLineParser args;
    args.setApplicationDescription(QStringLiteral("Companion app for the Mixeer fader controller"));
    args.addHelpOption();
    args.addVersionOption();
    const QCommandLineOption portOpt(QStringLiteral("port"),
                                     QStringLiteral("Connect to the serial <port> at start."),
                                     QStringLiteral("port"));
    const QCommandLineOption simOpt(QStringLiteral("sim"),
                                    QStringLiteral("Connect to the native64 simulator <elf>."),
                                    QStringLiteral("elf"));
    const QCommandLineOption pulseOpt(
        QStringLiteral("pulse-server"),
        QStringLiteral("Use the PulseAudio / PipeWire <server> instead of the session's."),
        QStringLiteral("server"));
    args.addOptions({portOpt, simOpt, pulseOpt});
    args.process(app);
#ifdef Q_OS_UNIX
    quitOnSignals(app);
#endif

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("Fusion"));

#ifdef MIXEER_HAVE_PULSE
    std::unique_ptr<mixeer::AudioBackend> audio =
        std::make_unique<mixeer::PulseBackend>(args.value(pulseOpt));
#else
    std::unique_ptr<mixeer::AudioBackend> audio = mixeer::createAudioBackend();
#endif
    DeviceController controller(audio.get());
    AudioEndpointController output(audio.get(), mixeer::AudioDirection::Output);
    AudioEndpointController input(audio.get(), mixeer::AudioDirection::Input);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {QStringLiteral("controller"), QVariant::fromValue(&controller)},
        {QStringLiteral("output"), QVariant::fromValue(&output)},
        {QStringLiteral("input"), QVariant::fromValue(&input)},
    });
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Mixeer.Companion", "Main");

    if (args.isSet(simOpt))
        controller.connectSimulator(args.value(simOpt));
    else if (args.isSet(portOpt))
        controller.connectSerial(args.value(portOpt));

    return QGuiApplication::exec();
}
