// Byte stream framing of the Mixeer protocol (docs/protocol.md, "Framing"):
//
//     0x00 | COBS(message | CRC-16/CCITT-FALSE, big-endian) | 0x00
//
// Bytes outside frames are text (boot log, shell output) and are collected
// line by line.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <cstdint>
#include <optional>

namespace mixeer {

inline constexpr qsizetype kMaxMessage = 256;

// CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, no reflection,
// no final XOR.
std::uint16_t crc16(QByteArrayView data);

QByteArray cobsEncode(QByteArrayView data);
// nullopt if `data` is not valid COBS (contains 0x00 or a code past the end).
std::optional<QByteArray> cobsDecode(QByteArrayView data);

// A complete frame, delimiters included. Asserts message.size() <= kMaxMessage.
QByteArray encodeFrame(QByteArrayView message);

// Splits a byte stream into messages and text lines. Feed it bytes in pieces
// of any size.
class FrameReader {
public:
    struct Output {
        QList<QByteArray> messages;  // intact CBOR messages, CRC stripped
        QList<QString> lines;        // text lines outside frames, without "\r\n"
    };

    Output feed(QByteArrayView data);

    // Frames dropped so far: bad COBS, bad CRC, too short or too long.
    int dropped() const { return dropped_; }

private:
    std::optional<QByteArray> decode() const;

    bool inFrame_ = false;
    bool overlong_ = false;
    QByteArray frame_;
    QByteArray text_;
    int dropped_ = 0;
};

}  // namespace mixeer
