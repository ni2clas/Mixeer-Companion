#pragma once

#include <mixeer/audio_backend.hpp>

#include <QObject>
#include <QtQmlIntegration>

// The default output or input of the computer, for QML.
class AudioEndpointController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("created by main()")

    Q_PROPERTY(bool present READ present NOTIFY changed)
    Q_PROPERTY(QString title READ title CONSTANT)
    Q_PROPERTY(QString description READ description NOTIFY changed)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY changed)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY changed)

public:
    AudioEndpointController(mixeer::AudioBackend *backend, mixeer::AudioDirection direction,
                            QObject *parent = nullptr);

    bool present() const { return endpoint().present; }
    QString title() const;
    QString description() const { return endpoint().description; }
    double volume() const { return endpoint().volume; }
    bool muted() const { return endpoint().muted; }

    void setVolume(double volume) { backend_->setVolume(direction_, volume); }
    void setMuted(bool muted) { backend_->setMuted(direction_, muted); }

signals:
    void changed();

private:
    mixeer::AudioEndpoint endpoint() const { return backend_->endpoint(direction_); }

    mixeer::AudioBackend *backend_;
    mixeer::AudioDirection direction_;
};
