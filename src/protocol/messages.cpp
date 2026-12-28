#include "mixeer/messages.hpp"

#include <QCborValue>

namespace mixeer {

QString describe(ChannelStatus status)
{
    switch (status) {
    case ChannelStatus::NotCalibrated: return QStringLiteral("not calibrated");
    case ChannelStatus::InUse: return QStringLiteral("in use");
    case ChannelStatus::NotConnected: return QStringLiteral("not connected");
    case ChannelStatus::CalibrationFailed: return QStringLiteral("calibration failed");
    }
    return QStringLiteral("status %1").arg(int(status));
}

QString describe(AckResult result)
{
    switch (result) {
    case AckResult::Done: return QStringLiteral("done");
    case AckResult::BadRequest: return QStringLiteral("bad request");
    case AckResult::ChannelNotInUse: return QStringLiteral("channel not in use");
    case AckResult::UnknownRequest: return QStringLiteral("unknown request");
    case AckResult::DeviceError: return QStringLiteral("device error");
    }
    return QStringLiteral("result %1").arg(int(result));
}

namespace {

QByteArray encode(MessageType type, RequestId id, QCborArray args = {})
{
    args.prepend(qint64(id));
    args.prepend(int(type));
    return args.toCborValue().toCbor();
}

bool isInt(const QCborValue &v) { return v.isInteger(); }

std::optional<int> toInt(const QCborValue &v, qint64 min, qint64 max)
{
    if (!v.isInteger())
        return std::nullopt;
    const qint64 i = v.toInteger();
    if (i < min || i > max)
        return std::nullopt;
    return int(i);
}

std::optional<Info> decodeInfo(const QCborArray &m)
{
    // [32, id, version, board, kinds, max_value, ...]
    if (m.size() < 6 || !isInt(m[2]) || !m[3].isString() || !m[4].isArray() || !isInt(m[5]))
        return std::nullopt;
    Info info;
    info.version = int(m[2].toInteger());
    info.board = m[3].toString();
    for (const QCborValue &k : m[4].toArray()) {
        auto kind = toInt(k, 0, 1);
        if (!kind)
            return std::nullopt;
        info.kinds.append(ChannelKind(*kind));
    }
    info.maxValue = int(m[5].toInteger());
    return info;
}

std::optional<QList<ChannelState>> decodeChannels(const QCborValue &v)
{
    if (!v.isArray())
        return std::nullopt;
    QList<ChannelState> channels;
    for (const QCborValue &c : v.toArray()) {
        // [value, muted, status, ...]
        const QCborArray a = c.toArray();
        if (!c.isArray() || a.size() < 3 || !isInt(a[0]) || !a[1].isBool() || !isInt(a[2]))
            return std::nullopt;
        channels.append({int(a[0].toInteger()), a[1].toBool(), ChannelStatus(a[2].toInteger())});
    }
    return channels;
}

}  // namespace

QByteArray encodeHello(RequestId id, int version)
{
    return encode(MessageType::Hello, id, {version});
}

QByteArray encodeGetState(RequestId id) { return encode(MessageType::GetState, id); }

QByteArray encodeSetValue(RequestId id, int channel, int value)
{
    return encode(MessageType::SetValue, id, {channel, value});
}

QByteArray encodeSetMute(RequestId id, int channel, bool muted)
{
    return encode(MessageType::SetMute, id, {channel, muted});
}

QByteArray encodeCalibrate(RequestId id, std::optional<int> channel)
{
    return encode(MessageType::Calibrate, id,
                  {channel ? QCborValue(*channel) : QCborValue(nullptr)});
}

QByteArray encodeForgetCalibration(RequestId id)
{
    return encode(MessageType::ForgetCalibration, id);
}

std::optional<DeviceMessage> decodeDeviceMessage(const QByteArray &cbor)
{
    QCborParserError err;
    const QCborValue v = QCborValue::fromCbor(cbor, &err);
    if (err.error != QCborError::NoError || !v.isArray())
        return std::nullopt;
    const QCborArray m = v.toArray();
    if (m.isEmpty() || !isInt(m[0]))
        return std::nullopt;
    const qint64 type = m[0].toInteger();

    if (type >= 32 && type <= 63) {
        const auto id = m.size() >= 2 ? toInt(m[1], 0, 0xFFFF) : std::nullopt;
        if (!id)
            return std::nullopt;
        const auto rid = RequestId(*id);
        switch (MessageType(type)) {
        case MessageType::Info:
            if (auto info = decodeInfo(m))
                return InfoReply{rid, *info};
            return std::nullopt;
        case MessageType::State:
            if (auto ch = m.size() >= 3 ? decodeChannels(m[2]) : std::nullopt)
                return StateReply{rid, *ch};
            return std::nullopt;
        case MessageType::Ack:
            if (m.size() >= 3 && isInt(m[2]))
                return AckReply{rid, AckResult(m[2].toInteger())};
            return std::nullopt;
        default:
            return OtherReply{rid, int(type)};
        }
    }

    switch (MessageType(type)) {
    case MessageType::Value:
        if (m.size() >= 3 && isInt(m[1]) && isInt(m[2]))
            return ValueNote{int(m[1].toInteger()), int(m[2].toInteger())};
        break;
    case MessageType::Mute:
        if (m.size() >= 3 && isInt(m[1]) && m[2].isBool())
            return MuteNote{int(m[1].toInteger()), m[2].toBool()};
        break;
    case MessageType::Channel:
        if (m.size() >= 3 && isInt(m[1]) && isInt(m[2]))
            return ChannelNote{int(m[1].toInteger()), ChannelStatus(m[2].toInteger())};
        break;
    case MessageType::Fault:
        if (m.size() >= 2 && m[1].isBool())
            return FaultNote{m[1].toBool()};
        break;
    default:
        break;  // requests echoed back, unknown notifications: ignored
    }
    return std::nullopt;
}

}  // namespace mixeer
