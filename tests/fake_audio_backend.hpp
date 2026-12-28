// An AudioBackend the test drives. Changes the app makes come back as
// endpointChanged() after `echoDelayMs`, like a sound server's events.
#pragma once

#include <mixeer/audio_backend.hpp>

#include <QList>
#include <QTimer>

#include <algorithm>
#include <array>

class FakeAudioBackend final : public mixeer::AudioBackend {
    Q_OBJECT
public:
    using Dir = mixeer::AudioDirection;

    explicit FakeAudioBackend(QObject *parent = nullptr) : AudioBackend(parent)
    {
        for (int i = 0; i < 2; ++i) {
            endpoints_[i].present = true;
            endpoints_[i].id = i == 0 ? QStringLiteral("speakers") : QStringLiteral("mic");
            endpoints_[i].description = endpoints_[i].id;
            endpoints_[i].volume = 0.5;
        }
    }

    bool isAvailable() const override { return available; }
    mixeer::AudioEndpoint endpoint(Dir d) const override { return endpoints_[slot(d)]; }

    void setVolume(Dir d, double volume) override
    {
        volume = std::clamp(volume, 0.0, 1.0);
        volumeCalls.append({d, volume});
        QTimer::singleShot(echoDelayMs, this, [this, d, volume] {
            endpoints_[slot(d)].volume = volume;
            emit endpointChanged(d);
        });
    }

    void setMuted(Dir d, bool muted) override
    {
        muteCalls.append({d, muted});
        QTimer::singleShot(echoDelayMs, this, [this, d, muted] {
            endpoints_[slot(d)].muted = muted;
            emit endpointChanged(d);
        });
    }

    // --- test side: another program changes something ---
    void external(Dir d, const mixeer::AudioEndpoint &e)
    {
        endpoints_[slot(d)] = e;
        emit endpointChanged(d);
    }
    void externalVolume(Dir d, double volume)
    {
        auto e = endpoint(d);
        e.volume = volume;
        external(d, e);
    }
    void externalMute(Dir d, bool muted)
    {
        auto e = endpoint(d);
        e.muted = muted;
        external(d, e);
    }

    struct VolumeCall {
        Dir direction;
        double volume;
    };
    struct MuteCall {
        Dir direction;
        bool muted;
    };
    QList<VolumeCall> volumeCalls;
    QList<MuteCall> muteCalls;
    int echoDelayMs = 0;
    bool available = true;

private:
    static int slot(Dir d) { return d == Dir::Output ? 0 : 1; }
    std::array<mixeer::AudioEndpoint, 2> endpoints_;
};
