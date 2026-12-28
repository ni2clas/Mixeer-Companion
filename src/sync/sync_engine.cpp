#include "mixeer/sync_engine.hpp"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(lcSync, "mixeer.sync")

namespace mixeer {

namespace {
// Differences up to this many counts are rounding, not changes. A desktop
// volume step (5 %) is about 51 counts.
constexpr int kDeadband = 2;
}  // namespace

SyncEngine::SyncEngine(Device *device, AudioBackend *audio, QObject *parent)
    : QObject(parent), device_(device), audio_(audio)
{
    for (auto dir : {AudioDirection::Output, AudioDirection::Input}) {
        Hold &h = hold(dir);
        h.timer.setSingleShot(true);
        h.timer.setInterval(400);
        connect(&h.timer, &QTimer::timeout, this, [this, dir] { onHoldOver(dir); });
    }

    connect(device_, &Device::valueReported, this, &SyncEngine::onValueReported);
    connect(device_, &Device::muteReported, this, &SyncEngine::onMuteReported);
    // connected, reconnected, or state reread: the computer's state is the truth
    connect(device_, &Device::channelsReset, this, &SyncEngine::applyAudioToAll);
    // a fader that just finished calibrating can now take a value
    connect(device_, &Device::statusReported, this, [this](int channel, ChannelStatus status) {
        if (status == ChannelStatus::InUse)
            applyAudioToChannel(channel);
    });
    connect(audio_, &AudioBackend::endpointChanged, this, &SyncEngine::onAudioChanged);
}

void SyncEngine::setHoldMs(int ms)
{
    for (Hold &h : holds_)
        h.timer.setInterval(ms);
}

int SyncEngine::toValue(double volume) const
{
    const int max = device_->info().maxValue;
    return int(std::lround(std::clamp(volume, 0.0, 1.0) * max));
}

double SyncEngine::toVolume(int value) const
{
    const int max = device_->info().maxValue;
    return max > 0 ? std::clamp(double(value) / max, 0.0, 1.0) : 0.0;
}

std::optional<AudioDirection> SyncEngine::binding(int channel) const
{
    const auto it = bindings_.constFind(channel);
    if (it == bindings_.cend())
        return std::nullopt;
    return *it;
}

void SyncEngine::setBinding(int channel, std::optional<AudioDirection> target)
{
    if (binding(channel) == target)
        return;
    if (target)
        bindings_.insert(channel, *target);
    else
        bindings_.remove(channel);
    emit bindingsChanged();
    applyAudioToChannel(channel);
}

void SyncEngine::setBindings(const QMap<int, AudioDirection> &bindings)
{
    if (bindings == bindings_)
        return;
    bindings_ = bindings;
    emit bindingsChanged();
    applyAudioToAll();
}

bool SyncEngine::usable(int channel) const
{
    return device_->isConnected() && channel >= 0 && channel < device_->channels().size()
           && device_->channels().at(channel).status == ChannelStatus::InUse;
}

QList<int> SyncEngine::channelsBoundTo(AudioDirection direction) const
{
    QList<int> channels;
    for (auto it = bindings_.cbegin(); it != bindings_.cend(); ++it)
        if (*it == direction)
            channels.append(it.key());
    return channels;
}

void SyncEngine::applyAudioToChannel(int channel)
{
    const auto target = binding(channel);
    if (!target || !usable(channel))
        return;
    const AudioEndpoint e = audio_->endpoint(*target);
    if (!audio_->isAvailable() || !e.present)
        return;
    const ChannelState &ch = device_->channels().at(channel);
    const int value = toValue(e.volume);  // a boost above 100 % puts it at the top
    if (std::abs(value - ch.value) > kDeadband)
        device_->setValue(channel, value);
    if (e.muted != ch.muted)
        device_->setMute(channel, e.muted);
}

void SyncEngine::applyAudioToAll()
{
    for (int channel : bindings_.keys())
        applyAudioToChannel(channel);
}

void SyncEngine::onValueReported(int channel, int value)
{
    const auto target = binding(channel);
    if (!target)
        return;
    Hold &h = hold(*target);
    h.lastChannel = channel;
    h.timer.start();  // restarts while the hand keeps moving
    audio_->setVolume(*target, toVolume(value));
}

void SyncEngine::onMuteReported(int channel, bool muted)
{
    const auto target = binding(channel);
    if (!target)
        return;
    // also comes for our own SET_MUTE: then the computer has that state already
    if (audio_->endpoint(*target).muted != muted)
        audio_->setMuted(*target, muted);
    // the other channels of the target show it too
    for (int other : channelsBoundTo(*target))
        if (other != channel && usable(other) && device_->channels().at(other).muted != muted)
            device_->setMute(other, muted);
}

void SyncEngine::onAudioChanged(AudioDirection direction)
{
    if (hold(direction).timer.isActive()) {
        // volume: echoes of what the hand set, settled when the hold is over.
        // Mute isn't echoed out of order (one state, compared on arrival).
        const bool muted = audio_->endpoint(direction).muted;
        for (int channel : channelsBoundTo(direction))
            if (usable(channel) && device_->channels().at(channel).muted != muted)
                device_->setMute(channel, muted);
        return;
    }
    for (int channel : channelsBoundTo(direction))
        applyAudioToChannel(channel);
}

void SyncEngine::onHoldOver(AudioDirection direction)
{
    Hold &h = hold(direction);
    const int leader = h.lastChannel;
    h.lastChannel = -1;
    if (binding(leader) != direction || !usable(leader)) {
        for (int channel : channelsBoundTo(direction))
            applyAudioToChannel(channel);
        return;
    }
    // the hand's last value wins
    const int value = device_->channels().at(leader).value;
    const AudioEndpoint e = audio_->endpoint(direction);
    if (e.present && std::abs(toValue(e.volume) - value) > kDeadband) {
        qCDebug(lcSync) << "settling" << (direction == AudioDirection::Output ? "output" : "input") << "to channel" << leader << value;
        audio_->setVolume(direction, toVolume(value));
    }
    for (int other : channelsBoundTo(direction)) {
        if (other == leader || !usable(other))
            continue;
        if (std::abs(device_->channels().at(other).value - value) > kDeadband)
            device_->setValue(other, value);
    }
}

}  // namespace mixeer
