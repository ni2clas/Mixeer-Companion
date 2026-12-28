// The computer's side: volume and mute of its default audio output and
// input. One implementation per platform (PulseAudio / PipeWire on Linux;
// WASAPI and CoreAudio later).
#pragma once

#include <QObject>
#include <QString>

#include <memory>

namespace mixeer {

enum class AudioDirection { Output, Input };

struct AudioEndpoint {
    bool present = false;  // there is a default device of this direction
    QString id;            // backend name, e.g. "alsa_output.pci-0000_00_1f.3.analog-stereo"
    QString description;   // for people, e.g. "Built-in Audio Analog Stereo"
    // 0.0 .. 1.0 = 0 % .. 100 % as volume controls show it; above 1.0 when
    // boosted elsewhere. On PulseAudio this scale is already perceptual
    // (cubic), so a linear fader maps onto it directly.
    double volume = 0.0;
    bool muted = false;

    friend bool operator==(const AudioEndpoint &, const AudioEndpoint &) = default;
};

class AudioBackend : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    // Connected to the sound server; endpoints are valid.
    virtual bool isAvailable() const = 0;
    virtual AudioEndpoint endpoint(AudioDirection direction) const = 0;

    // Asynchronous; endpointChanged() follows once the server applied it.
    // The latest value wins: while one change is in flight, newer ones
    // replace each other. `volume` is clamped to 0.0 .. 1.0; the balance
    // between the device's channels is kept.
    virtual void setVolume(AudioDirection direction, double volume) = 0;
    virtual void setMuted(AudioDirection direction, bool muted) = 0;

signals:
    void availableChanged(bool available);
    // Volume, mute or the device itself (a new default) changed, by this app
    // or anyone else.
    void endpointChanged(mixeer::AudioDirection direction);
};

// The backend of this platform, or one that is never available.
std::unique_ptr<AudioBackend> createAudioBackend(QObject *parent = nullptr);

}  // namespace mixeer
