// PulseAudio client API (libpulse). Also the way to talk to PipeWire, which
// serves the same API through pipewire-pulse.
//
// libpulse runs in its own thread (pa_threaded_mainloop). Its callbacks only
// post results to this object's thread; all state lives here.
#pragma once

#include "mixeer/audio_backend.hpp"

#include <QByteArray>
#include <QList>
#include <QTimer>

#include <array>
#include <optional>

struct pa_threaded_mainloop;
struct pa_context;

namespace mixeer {

class PulseBackend final : public AudioBackend {
    Q_OBJECT
public:
    // `server`: empty for the user's default server (PULSE_SERVER or the
    // session's socket); e.g. "unix:/run/user/1000/pulse/native" otherwise.
    explicit PulseBackend(const QString &server = {}, QObject *parent = nullptr);
    ~PulseBackend() override;

    bool isAvailable() const override { return available_; }
    AudioEndpoint endpoint(AudioDirection direction) const override;
    void setVolume(AudioDirection direction, double volume) override;
    void setMuted(AudioDirection direction, bool muted) override;

    // Waits between connection attempts while the server is gone.
    void setReconnectInterval(int ms) { reconnect_.setInterval(ms); }

private:
    struct Connection;  // one pa_context and what its callbacks need
    friend struct Connection;

    struct Side {
        AudioEndpoint endpoint;
        QList<quint32> channelVolumes;  // pa_cvolume values, to keep the balance
        bool volumeInFlight = false;
        bool muteInFlight = false;
        std::optional<double> nextVolume;
        std::optional<bool> nextMute;
    };

    void connectToServer();
    void disconnectFromServer();

    // posted from the PulseAudio thread
    void onReady(int generation);
    void onLost(int generation, const QString &reason);
    void onEndpoint(int generation, AudioDirection direction, const AudioEndpoint &endpoint,
                    const QList<quint32> &channelVolumes);
    void onOperationDone(int generation, AudioDirection direction, bool isVolume, bool ok);

    void sendVolume(AudioDirection direction, double volume);
    void sendMute(AudioDirection direction, bool muted);
    void updateEndpoint(AudioDirection direction, const AudioEndpoint &endpoint);

    Side &side(AudioDirection d) { return sides_[d == AudioDirection::Output ? 0 : 1]; }
    const Side &side(AudioDirection d) const { return sides_[d == AudioDirection::Output ? 0 : 1]; }

    QByteArray server_;
    pa_threaded_mainloop *mainloop_ = nullptr;
    Connection *connection_ = nullptr;
    int generation_ = 0;
    bool available_ = false;
    std::array<Side, 2> sides_;
    QTimer reconnect_;
};

}  // namespace mixeer
