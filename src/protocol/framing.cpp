#include "mixeer/framing.hpp"

#include <QtGlobal>

namespace mixeer {

namespace {
// COBS grows data by one byte per 254 plus one; a frame can't get longer.
constexpr qsizetype kMaxEncoded = (kMaxMessage + 2) + (kMaxMessage + 2) / 254 + 1;
}  // namespace

std::uint16_t crc16(QByteArrayView data)
{
    std::uint16_t crc = 0xFFFF;
    for (char c : data) {
        crc ^= std::uint16_t(std::uint8_t(c)) << 8;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x8000) ? std::uint16_t((crc << 1) ^ 0x1021) : std::uint16_t(crc << 1);
    }
    return crc;
}

QByteArray cobsEncode(QByteArrayView data)
{
    QByteArray out;
    out.reserve(data.size() + data.size() / 254 + 2);
    out.append('\0');  // placeholder for the first code byte
    qsizetype codePos = 0;
    std::uint8_t code = 1;
    for (char c : data) {
        if (c == '\0') {
            out[codePos] = char(code);
            codePos = out.size();
            code = 1;
            out.append('\0');
            continue;
        }
        out.append(c);
        if (++code == 0xFF) {
            out[codePos] = char(code);
            codePos = out.size();
            code = 1;
            out.append('\0');
        }
    }
    out[codePos] = char(code);
    return out;
}

std::optional<QByteArray> cobsDecode(QByteArrayView data)
{
    QByteArray out;
    out.reserve(data.size());
    qsizetype i = 0;
    while (i < data.size()) {
        const auto code = std::uint8_t(data[i++]);
        if (code == 0 || i + code - 1 > data.size())
            return std::nullopt;
        const QByteArrayView block = data.sliced(i, code - 1);
        if (block.contains('\0'))
            return std::nullopt;
        out.append(block);
        i += code - 1;
        if (code != 0xFF && i < data.size())
            out.append('\0');
    }
    return out;
}

QByteArray encodeFrame(QByteArrayView message)
{
    Q_ASSERT(message.size() <= kMaxMessage);
    QByteArray payload = message.toByteArray();
    const std::uint16_t crc = crc16(message);
    payload.append(char(crc >> 8));
    payload.append(char(crc & 0xFF));

    QByteArray frame;
    frame.append('\0');
    frame.append(cobsEncode(payload));
    frame.append('\0');
    return frame;
}

FrameReader::Output FrameReader::feed(QByteArrayView data)
{
    Output out;
    for (char c : data) {
        if (!inFrame_) {
            if (c == '\0') {
                inFrame_ = true;
                overlong_ = false;
                frame_.clear();
            } else if (c == '\n') {
                if (text_.endsWith('\r'))
                    text_.chop(1);
                out.lines.append(QString::fromUtf8(text_));
                text_.clear();
            } else {
                text_.append(c);
            }
            continue;
        }
        if (c != '\0') {
            if (frame_.size() < kMaxEncoded)
                frame_.append(c);
            else
                overlong_ = true;  // keep reading up to the delimiter, then drop
            continue;
        }
        if (frame_.isEmpty() && !overlong_)
            continue;  // 0x00 0x00: still waiting for the frame
        inFrame_ = false;
        if (auto msg = overlong_ ? std::nullopt : decode())
            out.messages.append(*msg);
        else
            ++dropped_;
    }
    return out;
}

std::optional<QByteArray> FrameReader::decode() const
{
    auto payload = cobsDecode(frame_);
    if (!payload || payload->size() < 3 || payload->size() > kMaxMessage + 2)
        return std::nullopt;
    const QByteArray msg = payload->first(payload->size() - 2);
    const auto hi = std::uint8_t(payload->at(payload->size() - 2));
    const auto lo = std::uint8_t(payload->at(payload->size() - 1));
    if (crc16(msg) != std::uint16_t(hi << 8 | lo))
        return std::nullopt;
    return msg;
}

}  // namespace mixeer
