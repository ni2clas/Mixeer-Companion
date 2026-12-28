// Mixeer protocol messages, version 1 (docs/protocol.md in the firmware
// repository, "Messages"). Every message is a CBOR array whose first element
// is its type.
#pragma once

#include <QByteArray>
#include <QCborArray>
#include <QList>
#include <QString>

#include <cstdint>
#include <optional>
#include <variant>

namespace mixeer {

inline constexpr int kProtocolVersion = 1;

enum class MessageType : int {
    // requests, host -> device
    Hello = 1,
    GetState = 2,
    SetValue = 3,
    SetMute = 4,
    Calibrate = 5,
    ForgetCalibration = 6,
    // replies
    Info = 32,
    State = 33,
    Ack = 34,
    // notifications
    Value = 64,
    Mute = 65,
    Channel = 66,
    Fault = 67,
};

enum class ChannelKind : int { Fader = 0, Encoder = 1 };

enum class ChannelStatus : int {
    NotCalibrated = 0,
    InUse = 1,
    NotConnected = 2,
    CalibrationFailed = 3,
};

enum class AckResult : int {
    Done = 0,
    BadRequest = 1,
    ChannelNotInUse = 2,
    UnknownRequest = 3,
    DeviceError = 4,
};

QString describe(ChannelStatus status);
QString describe(AckResult result);

using RequestId = std::uint16_t;

struct Info {
    int version = 0;
    QString board;
    QList<ChannelKind> kinds;  // one per channel slot
    int maxValue = 0;
};

struct ChannelState {
    int value = 0;
    bool muted = false;
    ChannelStatus status = ChannelStatus::NotCalibrated;

    friend bool operator==(const ChannelState &, const ChannelState &) = default;
};

// --- requests (encoded CBOR, ready for framing) --------------------------

QByteArray encodeHello(RequestId id, int version = kProtocolVersion);
QByteArray encodeGetState(RequestId id);
QByteArray encodeSetValue(RequestId id, int channel, int value);
QByteArray encodeSetMute(RequestId id, int channel, bool muted);
// channel = nullopt: all fader slots
QByteArray encodeCalibrate(RequestId id, std::optional<int> channel);
QByteArray encodeForgetCalibration(RequestId id);

// --- messages from the device --------------------------------------------

struct InfoReply {
    RequestId id;
    Info info;
};
struct StateReply {
    RequestId id;
    QList<ChannelState> channels;
};
struct AckReply {
    RequestId id;
    AckResult result;
};
struct ValueNote {
    int channel;
    int value;
};
struct MuteNote {
    int channel;
    bool muted;
};
struct ChannelNote {
    int channel;
    ChannelStatus status;
};
struct FaultNote {
    bool active;
};
// A reply of a type this host doesn't know: still ends the request `id`.
struct OtherReply {
    RequestId id;
    int type;
};

using DeviceMessage = std::variant<InfoReply, StateReply, AckReply, ValueNote, MuteNote,
                                   ChannelNote, FaultNote, OtherReply>;

// nullopt for anything malformed and for unknown notification types, which
// a host ignores. Extra trailing fields are ignored (protocol rule).
std::optional<DeviceMessage> decodeDeviceMessage(const QByteArray &cbor);

}  // namespace mixeer
