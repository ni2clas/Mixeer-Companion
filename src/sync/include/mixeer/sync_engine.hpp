// Keeps Mixeer channels and the computer's audio in step: a channel bound to
// the default output or input moves with its volume and mute, both ways.
//
// Who wins:
// - Binding a channel, connecting the device, or a new default device: the
//   computer. Its volume is the current truth; the fader moves there.
// - Afterwards the last one to move. A hand on a fader or encoder sets the
//   volume; a volume change elsewhere moves the fader.
// - The fader's range ends at 100 %. Moving it sets at most 100 %, also when
//   the volume was boosted above that elsewhere; a boost made elsewhere
//   stays until the fader moves (the fader just sits at the top).
//
// Echoes: while a hand moves a channel, the sound server reports the volumes
// it was set to, often older ones than the hand is at now. Changes of that
// output / input are therefore not sent back to the device while the hand
// is active and for `holdMs` afterwards. Then both sides are compared once:
// the fader's last value wins, and other channels bound to the same target
// follow it.
#pragma once

#include <mixeer/audio_backend.hpp>
#include <mixeer/device.hpp>

#include <QMap>
#include <QObject>
#include <QTimer>

#include <array>
#include <optional>

namespace mixeer {

class SyncEngine : public QObject {
    Q_OBJECT
public:
    SyncEngine(Device *device, AudioBackend *audio, QObject *parent = nullptr);

    // nullopt: the channel is not bound. Binding applies the computer's
    // state to the channel at once.
    void setBinding(int channel, std::optional<AudioDirection> target);
    std::optional<AudioDirection> binding(int channel) const;
    QMap<int, AudioDirection> bindings() const { return bindings_; }
    // Replaces all bindings (e.g. loaded from the settings).
    void setBindings(const QMap<int, AudioDirection> &bindings);

    void setHoldMs(int ms);

    // Fader / encoder value <-> volume 0.0 .. 1.0, for this device's range.
    int toValue(double volume) const;
    double toVolume(int value) const;

signals:
    void bindingsChanged();

private:
    struct Hold {
        QTimer timer;          // runs while a hand is active on the target
        int lastChannel = -1;  // the channel the hand moved last
    };

    void onValueReported(int channel, int value);
    void onMuteReported(int channel, bool muted);
    void onAudioChanged(AudioDirection direction);
    void onHoldOver(AudioDirection direction);

    // Moves `channel` to the computer's state of its target.
    void applyAudioToChannel(int channel);
    void applyAudioToAll();
    QList<int> channelsBoundTo(AudioDirection direction) const;
    bool usable(int channel) const;
    Hold &hold(AudioDirection d) { return holds_[d == AudioDirection::Output ? 0 : 1]; }

    Device *device_;
    AudioBackend *audio_;
    QMap<int, AudioDirection> bindings_;
    std::array<Hold, 2> holds_;
};

}  // namespace mixeer
