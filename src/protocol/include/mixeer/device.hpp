// A session with one Mixeer device over a byte stream transport: the HELLO
// handshake, requests and their replies, notifications, and a cache of the
// channel states.
#pragma once

#include "mixeer/framing.hpp"
#include "mixeer/messages.hpp"
#include "mixeer/transport.hpp"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>

#include <memory>
#include <optional>

namespace mixeer {

class Device : public QObject {
    Q_OBJECT
public:
    enum class State {
        Disconnected,
        Opening,    // transport opening
        Handshake,  // HELLO sent, waiting for INFO and STATE
        Connected,
    };
    Q_ENUM(State)

    struct Timeouts {
        int handshakeMs = 6000;  // an ESP32 DevKit may reset and boot on open
        int helloRetryMs = 500;
        int requestMs = 2000;
    };

    explicit Device(QObject *parent = nullptr);
    ~Device() override;

    // Takes the transport, opens it and starts the session.
    void open(std::unique_ptr<Transport> transport);
    void close();

    State state() const { return state_; }
    bool isConnected() const { return state_ == State::Connected; }
    QString transportName() const;
    void setTimeouts(const Timeouts &t) { timeouts_ = t; }

    // Valid once connected.
    const Info &info() const { return info_; }
    const QList<ChannelState> &channels() const { return channels_; }

    // Moves fader / sets encoder `channel`. The latest value wins: while one
    // SET_VALUE of the channel waits for its ACK, newer values replace each
    // other and only the last one is sent when the ACK arrives. The cache
    // takes the value at once.
    void setValue(int channel, int value);
    // Same coalescing as setValue.
    void setMute(int channel, bool muted);
    // channel = nullopt: all fader slots. Faders move!
    RequestId calibrate(std::optional<int> channel);
    RequestId forgetCalibration();
    // GET_STATE; channelsReset() follows.
    RequestId refreshState();
    // A line for the device's shell, e.g. "sim turn 6 3" in the simulator.
    void sendShellLine(const QString &line);

signals:
    void stateChanged(mixeer::Device::State state);
    // Handshake done: info() and channels() are valid.
    void connected();
    // `reason` is empty after close().
    void disconnected(const QString &reason);

    // The whole channel list was replaced (connect, refreshState).
    void channelsReset();
    // Any change of one channel's cached state, whatever caused it.
    void channelChanged(int channel);

    // Reported by the device: a hand moved a fader, an encoder was turned, or
    // a fader stopped short of its target.
    void valueReported(int channel, int value);
    // Reported by the device: button, shell, or a SET_MUTE.
    void muteReported(int channel, bool muted);
    void statusReported(int channel, mixeer::ChannelStatus status);
    void faultReported(bool active);

    // Ends every request: `error` is empty on success.
    void requestFinished(mixeer::RequestId id, const QString &error);
    // Shell text the device printed outside frames.
    void textLine(const QString &line);

private:
    struct Pending {
        MessageType type;
        int channel = -1;
        QElapsedTimer age;
    };
    // Per channel: the SET_VALUE / SET_MUTE in flight and what comes next.
    template<typename T>
    struct Coalesced {
        std::optional<RequestId> inFlight;
        std::optional<T> next;
    };

    void setState(State s);
    void onOpened();
    void onData(const QByteArray &data);
    void onTransportClosed(const QString &reason);
    void onMessage(const DeviceMessage &msg);
    void onTick();
    void sendHello();
    RequestId send(MessageType type, RequestId id, int channel, const QByteArray &cbor);
    RequestId nextId() { return nextId_++; }
    void finish(RequestId id, const QString &error);
    void sendValue(int channel, int value);
    void sendMute(int channel, bool muted);
    bool validChannel(int channel) const { return channel >= 0 && channel < channels_.size(); }
    void teardown();
    void abort(const QString &reason);
    void fail(const QString &reason);

    std::unique_ptr<Transport> transport_;
    FrameReader reader_;
    State state_ = State::Disconnected;
    Timeouts timeouts_;
    Info info_;
    QList<ChannelState> channels_;

    RequestId nextId_ = 1;
    QHash<RequestId, Pending> pending_;
    QHash<int, Coalesced<int>> values_;
    QHash<int, Coalesced<bool>> mutes_;
    std::optional<RequestId> stateRequest_;  // GET_STATE of the handshake

    QTimer tick_;
    QElapsedTimer handshakeAge_;
    QElapsedTimer helloAge_;
};

}  // namespace mixeer
