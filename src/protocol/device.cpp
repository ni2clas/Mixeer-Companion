#include "mixeer/device.hpp"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcDevice, "mixeer.device")

namespace mixeer {

Device::Device(QObject *parent) : QObject(parent)
{
    tick_.setInterval(50);
    connect(&tick_, &QTimer::timeout, this, &Device::onTick);
}

Device::~Device()
{
    if (transport_)
        transport_->disconnect(this);
}

QString Device::transportName() const { return transport_ ? transport_->name() : QString(); }

void Device::open(std::unique_ptr<Transport> transport)
{
    close();
    transport_ = std::move(transport);
    // a child: once retired with deleteLater() (see teardown), it is still
    // deleted with the device when no event loop runs any more
    transport_->setParent(this);
    reader_ = {};
    connect(transport_.get(), &Transport::opened, this, &Device::onOpened);
    connect(transport_.get(), &Transport::dataReceived, this, &Device::onData);
    connect(transport_.get(), &Transport::closed, this, &Device::onTransportClosed);
    setState(State::Opening);
    transport_->open();
}

void Device::close()
{
    if (!transport_)
        return;
    teardown();
    fail({});
}

void Device::abort(const QString &reason)
{
    qCWarning(lcDevice) << reason;
    teardown();
    fail(reason);
}

void Device::teardown()
{
    if (!transport_)
        return;
    transport_->disconnect(this);
    transport_->close();
    // deleted later: this may run inside one of the transport's signals
    transport_.release()->deleteLater();
}

void Device::setState(State s)
{
    if (s == state_)
        return;
    state_ = s;
    emit stateChanged(s);
}

void Device::fail(const QString &reason)
{
    tick_.stop();
    const auto ids = pending_.keys();
    pending_.clear();
    values_.clear();
    mutes_.clear();
    stateRequest_.reset();
    for (RequestId id : ids)
        emit requestFinished(id, QStringLiteral("disconnected"));
    const bool wasOpen = state_ != State::Disconnected;
    setState(State::Disconnected);
    if (wasOpen)
        emit disconnected(reason);
}

void Device::onTransportClosed(const QString &reason)
{
    qCInfo(lcDevice) << "transport closed:" << reason;
    teardown();
    fail(reason.isEmpty() ? QStringLiteral("connection closed") : reason);
}

void Device::onOpened()
{
    setState(State::Handshake);
    handshakeAge_.start();
    tick_.start();
    sendHello();
}

void Device::sendHello()
{
    helloAge_.start();
    const RequestId id = nextId();
    send(MessageType::Hello, id, -1, encodeHello(id));
}

void Device::onTick()
{
    if (state_ == State::Handshake && !stateRequest_) {
        if (handshakeAge_.hasExpired(timeouts_.handshakeMs)) {
            abort(QStringLiteral("the device does not answer HELLO"));
            return;
        }
        if (helloAge_.hasExpired(timeouts_.helloRetryMs))
            sendHello();
    }

    QList<RequestId> expired;
    for (auto it = pending_.cbegin(); it != pending_.cend(); ++it) {
        if (it->age.hasExpired(timeouts_.requestMs))
            expired.append(it.key());
    }
    for (RequestId id : expired)
        finish(id, QStringLiteral("no reply"));
}

RequestId Device::send(MessageType type, RequestId id, int channel, const QByteArray &cbor)
{
    // HELLOs aren't tracked: unanswered ones are superseded by the retries
    if (type != MessageType::Hello) {
        Pending p{type, channel, {}};
        p.age.start();
        pending_.insert(id, p);
    }
    if (transport_)
        transport_->write(encodeFrame(cbor));
    return id;
}

void Device::onData(const QByteArray &data)
{
    const FrameReader::Output out = reader_.feed(data);
    for (const QString &line : out.lines)
        emit textLine(line);
    for (const QByteArray &raw : out.messages) {
        if (auto msg = decodeDeviceMessage(raw))
            onMessage(*msg);
        else
            qCDebug(lcDevice) << "ignored message" << raw.toHex(' ');
    }
}

void Device::onMessage(const DeviceMessage &msg)
{
    if (const auto *r = std::get_if<InfoReply>(&msg)) {
        if (state_ != State::Handshake || stateRequest_)
            return;  // a late answer to a retried HELLO
        if (r->info.version != kProtocolVersion) {
            abort(QStringLiteral("unsupported protocol version %1").arg(r->info.version));
            return;
        }
        info_ = r->info;
        stateRequest_ = refreshState();
        return;
    }
    if (const auto *r = std::get_if<StateReply>(&msg)) {
        if (!pending_.contains(r->id))
            return;
        channels_ = r->channels;
        // a device sends one entry per slot; don't trust it blindly
        channels_.resize(info_.kinds.size());
        const bool handshake = stateRequest_ == r->id;
        if (handshake)
            stateRequest_.reset();
        finish(r->id, {});
        // connected first: listeners to channelsReset may already send requests
        if (handshake)
            setState(State::Connected);
        emit channelsReset();
        if (handshake)
            emit connected();
        return;
    }
    if (const auto *r = std::get_if<AckReply>(&msg)) {
        finish(r->id, r->result == AckResult::Done ? QString() : describe(r->result));
        return;
    }
    if (const auto *r = std::get_if<OtherReply>(&msg)) {
        finish(r->id, QStringLiteral("unexpected reply type %1").arg(r->type));
        return;
    }
    if (const auto *n = std::get_if<ValueNote>(&msg)) {
        if (!validChannel(n->channel))
            return;
        channels_[n->channel].value = n->value;
        // a hand on the fader overrides values still waiting to be sent
        values_[n->channel].next.reset();
        emit valueReported(n->channel, n->value);
        emit channelChanged(n->channel);
        return;
    }
    if (const auto *n = std::get_if<MuteNote>(&msg)) {
        if (!validChannel(n->channel))
            return;
        // a SET_MUTE still in flight or queued decides the final state
        const auto &m = mutes_.value(n->channel);
        if (!m.inFlight && !m.next)
            channels_[n->channel].muted = n->muted;
        emit muteReported(n->channel, n->muted);
        emit channelChanged(n->channel);
        return;
    }
    if (const auto *n = std::get_if<ChannelNote>(&msg)) {
        if (!validChannel(n->channel))
            return;
        channels_[n->channel].status = n->status;
        emit statusReported(n->channel, n->status);
        emit channelChanged(n->channel);
        return;
    }
    if (const auto *n = std::get_if<FaultNote>(&msg)) {
        emit faultReported(n->active);
        return;
    }
}

void Device::finish(RequestId id, const QString &error)
{
    const auto it = pending_.constFind(id);
    if (it == pending_.cend())
        return;
    const Pending p = *it;
    pending_.erase(it);

    if (p.type == MessageType::SetValue && values_.contains(p.channel)) {
        auto &slot = values_[p.channel];
        if (slot.inFlight == id) {
            slot.inFlight.reset();
            if (slot.next) {
                const int v = *slot.next;
                slot.next.reset();
                sendValue(p.channel, v);
            }
        }
    } else if (p.type == MessageType::SetMute && mutes_.contains(p.channel)) {
        auto &slot = mutes_[p.channel];
        if (slot.inFlight == id) {
            slot.inFlight.reset();
            if (slot.next) {
                const bool m = *slot.next;
                slot.next.reset();
                sendMute(p.channel, m);
            }
        }
    }

    if (!error.isEmpty()) {
        qCInfo(lcDevice) << "request" << id << "failed:" << error;
        if (p.type == MessageType::GetState && stateRequest_ == id) {
            emit requestFinished(id, error);
            abort(QStringLiteral("GET_STATE failed: %1").arg(error));
            return;
        }
        // the cache took a value the device refused: read the truth back
        if ((p.type == MessageType::SetValue || p.type == MessageType::SetMute) && isConnected())
            refreshState();
    }
    emit requestFinished(id, error);
}

void Device::setValue(int channel, int value)
{
    if (!isConnected() || !validChannel(channel))
        return;
    value = std::clamp(value, 0, info_.maxValue);
    if (channels_[channel].value != value) {
        channels_[channel].value = value;
        emit channelChanged(channel);
    }
    auto &slot = values_[channel];
    if (slot.inFlight)
        slot.next = value;
    else
        sendValue(channel, value);
}

void Device::sendValue(int channel, int value)
{
    const RequestId id = nextId();
    send(MessageType::SetValue, id, channel, encodeSetValue(id, channel, value));
    values_[channel].inFlight = id;
}

void Device::setMute(int channel, bool muted)
{
    if (!isConnected() || !validChannel(channel))
        return;
    if (channels_[channel].muted != muted) {
        channels_[channel].muted = muted;
        emit channelChanged(channel);
    }
    auto &slot = mutes_[channel];
    if (slot.inFlight)
        slot.next = muted;
    else
        sendMute(channel, muted);
}

void Device::sendMute(int channel, bool muted)
{
    const RequestId id = nextId();
    send(MessageType::SetMute, id, channel, encodeSetMute(id, channel, muted));
    mutes_[channel].inFlight = id;
}

RequestId Device::calibrate(std::optional<int> channel)
{
    const RequestId id = nextId();
    return send(MessageType::Calibrate, id, channel.value_or(-1), encodeCalibrate(id, channel));
}

RequestId Device::forgetCalibration()
{
    const RequestId id = nextId();
    return send(MessageType::ForgetCalibration, id, -1, encodeForgetCalibration(id));
}

RequestId Device::refreshState()
{
    const RequestId id = nextId();
    return send(MessageType::GetState, id, -1, encodeGetState(id));
}

void Device::sendShellLine(const QString &line)
{
    if (transport_)
        transport_->write(line.toUtf8() + '\n');
}

}  // namespace mixeer
