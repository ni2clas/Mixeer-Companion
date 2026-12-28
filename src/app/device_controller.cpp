#include "device_controller.hpp"

#include <mixeer/process_transport.hpp>
#include <mixeer/serial_transport.hpp>

#include <QLoggingCategory>
#include <QSerialPortInfo>

Q_LOGGING_CATEGORY(lcApp, "mixeer.app")

using mixeer::Device;

DeviceController::DeviceController(QObject *parent) : QObject(parent)
{
    reconnect_.setSingleShot(true);
    reconnect_.setInterval(2000);
    connect(&reconnect_, &QTimer::timeout, this, &DeviceController::start);

    connect(&device_, &Device::stateChanged, this, &DeviceController::connectionStateChanged);
    connect(&device_, &Device::connected, this, [this] {
        setStatus(tr("Connected to %1 (%2 channels)")
                      .arg(device_.info().board)
                      .arg(device_.info().kinds.size()));
    });
    connect(&device_, &Device::disconnected, this, [this](const QString &reason) {
        if (reason.isEmpty()) {
            setStatus(tr("Disconnected"));
            return;
        }
        // a serial device comes back after a reset or when plugged in again
        if (targetKind_ == TargetKind::Serial) {
            setStatus(tr("%1 — retrying").arg(reason));
            reconnect_.start();
        } else {
            setStatus(reason);
        }
    });
    connect(&device_, &Device::faultReported, this, [this](bool active) {
        if (active)
            setStatus(tr("Motor driver fault: all motors off"));
    });

    refreshPorts();
    setStatus(tr("Not connected"));
}

DeviceController::ConnectionState DeviceController::connectionState() const
{
    switch (device_.state()) {
    case Device::State::Disconnected: return ConnectionState::Disconnected;
    case Device::State::Opening:
    case Device::State::Handshake: return ConnectionState::Connecting;
    case Device::State::Connected: return ConnectionState::Connected;
    }
    return ConnectionState::Disconnected;
}

QString DeviceController::board() const
{
    return device_.isConnected() ? device_.info().board : QString();
}

void DeviceController::refreshPorts()
{
    QStringList ports;
    for (const QSerialPortInfo &p : QSerialPortInfo::availablePorts()) {
        // skip the dozens of legacy /dev/ttyS* without hardware behind them
        if (p.hasVendorIdentifier() || !p.portName().startsWith(QLatin1String("ttyS")))
            ports.append(p.systemLocation());
    }
    ports.sort();
    if (ports != ports_) {
        ports_ = ports;
        emit portsChanged();
    }
}

void DeviceController::connectSerial(const QString &port)
{
    setTarget(TargetKind::Serial, port);
    start();
}

void DeviceController::connectSimulator(const QString &elf)
{
    setTarget(TargetKind::Simulator, elf);
    start();
}

void DeviceController::disconnectDevice()
{
    setTarget(TargetKind::None, {});
    reconnect_.stop();
    device_.close();
}

void DeviceController::start()
{
    reconnect_.stop();
    std::unique_ptr<mixeer::Transport> transport;
    switch (targetKind_) {
    case TargetKind::None:
        return;
    case TargetKind::Serial:
        transport = std::make_unique<mixeer::SerialTransport>(target_);
        break;
    case TargetKind::Simulator:
        transport = std::make_unique<mixeer::ProcessTransport>(target_);
        break;
    }
    const QString name = transport->name();
    device_.open(std::move(transport));  // closes a previous session first
    setStatus(tr("Connecting to %1 …").arg(name));
}

void DeviceController::setStatus(const QString &text)
{
    if (text == statusText_)
        return;
    statusText_ = text;
    qCInfo(lcApp).noquote() << "status:" << text;
    emit statusTextChanged();
}

void DeviceController::setTarget(TargetKind kind, const QString &target)
{
    targetKind_ = kind;
    if (target != target_) {
        target_ = target;
        emit targetChanged();
    }
}
