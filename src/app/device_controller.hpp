#pragma once

#include "channel_model.hpp"

#include <mixeer/device.hpp>
#include <mixeer/sync_engine.hpp>

#include <QObject>
#include <QTimer>
#include <QtQmlIntegration>

// Connects to a Mixeer and exposes the session to QML. Reconnects on its own
// when a serial device goes away (unplugged, reset). Owns the sync engine and
// keeps its bindings in the settings, per board.
class DeviceController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("created by main()")

    Q_PROPERTY(ConnectionState connectionState READ connectionState NOTIFY connectionStateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString board READ board NOTIFY connectionStateChanged)
    Q_PROPERTY(QString target READ target NOTIFY targetChanged)
    Q_PROPERTY(QStringList ports READ ports NOTIFY portsChanged)
    Q_PROPERTY(ChannelModel *channels READ channels CONSTANT)

public:
    enum class ConnectionState { Disconnected, Connecting, Connected };
    Q_ENUM(ConnectionState)

    explicit DeviceController(mixeer::AudioBackend *audio, QObject *parent = nullptr);

    ConnectionState connectionState() const;
    QString statusText() const { return statusText_; }
    QString board() const;
    QString target() const { return target_; }
    QStringList ports() const { return ports_; }
    ChannelModel *channels() { return &channels_; }
    mixeer::Device *device() { return &device_; }
    mixeer::SyncEngine *sync() { return &sync_; }

    Q_INVOKABLE void refreshPorts();
    Q_INVOKABLE void connectSerial(const QString &port);
    // The firmware's native64 build, e.g. ../Mixeer/firmware/bin/native64/mixeer.elf
    Q_INVOKABLE void connectSimulator(const QString &elf);
    Q_INVOKABLE void disconnectDevice();

signals:
    void connectionStateChanged();
    void statusTextChanged();
    void targetChanged();
    void portsChanged();

private:
    enum class TargetKind { None, Serial, Simulator };

    void start();
    void setStatus(const QString &text);
    void setTarget(TargetKind kind, const QString &target);
    void loadBindings();
    void saveBindings();

    mixeer::Device device_;
    mixeer::SyncEngine sync_;
    ChannelModel channels_{&device_, &sync_};
    TargetKind targetKind_ = TargetKind::None;
    QString target_;
    QString statusText_;
    QStringList ports_;
    QTimer reconnect_;
};
