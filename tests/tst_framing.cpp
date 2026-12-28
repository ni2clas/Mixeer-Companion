#include <mixeer/framing.hpp>

#include <QRandomGenerator>
#include <QTest>

using namespace mixeer;

class TestFraming : public QObject {
    Q_OBJECT
private slots:
    void crcCheckValue()
    {
        QCOMPARE(crc16("123456789"), std::uint16_t(0x29B1));  // CRC-16/CCITT-FALSE
    }

    void cobsKnownVectors()
    {
        // from the COBS paper / Wikipedia examples
        QCOMPARE(cobsEncode(QByteArray("\x00", 1)), QByteArray("\x01\x01", 2));
        QCOMPARE(cobsEncode(QByteArray("\x00\x00", 2)), QByteArray("\x01\x01\x01", 3));
        QCOMPARE(cobsEncode(QByteArray("\x11\x22\x00\x33", 4)), QByteArray("\x03\x11\x22\x02\x33", 5));
        QCOMPARE(cobsEncode(QByteArray("\x11\x00\x00\x00", 4)), QByteArray("\x02\x11\x01\x01\x01", 5));
    }

    void cobsRoundTrip()
    {
        QList<QByteArray> cases = {QByteArray(), QByteArray(1, '\0'), QByteArray(300, '\0')};
        QByteArray seq;
        for (int i = 1; i < 256; ++i)
            seq.append(char(i));
        cases.append(seq.first(254));
        cases.append(seq);
        auto *rnd = QRandomGenerator::global();
        for (int n = 0; n < 200; ++n) {
            QByteArray data(rnd->bounded(600), Qt::Uninitialized);
            for (char &c : data)
                c = rnd->bounded(3) ? char(rnd->bounded(256)) : '\0';
            cases.append(data);
        }
        for (const QByteArray &data : cases) {
            const QByteArray enc = cobsEncode(data);
            QVERIFY(!enc.contains('\0'));
            QCOMPARE(cobsDecode(enc), data);
        }
    }

    void cobsRejectsMalformed()
    {
        QVERIFY(!cobsDecode(QByteArray("\x05\x11", 2)));      // code past the end
        QVERIFY(!cobsDecode(QByteArray("\x03\x00\x11", 3)));  // contains 0x00
    }

    void readerSplitsTextAndFrames()
    {
        FrameReader r;
        const QByteArray stream = QByteArray("boot\r\n> ") + encodeFrame("\x82\x01\x02")
                                  + QByteArray("shell\n") + encodeFrame("\x80");
        QList<QByteArray> msgs;
        QList<QString> lines;
        for (qsizetype i = 0; i < stream.size(); i += 3) {  // arrives in pieces
            const auto out = r.feed(QByteArrayView(stream).sliced(i, qMin(3, stream.size() - i)));
            msgs += out.messages;
            lines += out.lines;
        }
        QCOMPARE(msgs, (QList<QByteArray>{"\x82\x01\x02", "\x80"}));
        QCOMPARE(lines, (QList<QString>{"boot", "> shell"}));
        QCOMPARE(r.dropped(), 0);
    }

    void readerDropsBrokenFrames()
    {
        FrameReader r;
        const QByteArray good = encodeFrame("\x81\x05");
        QByteArray bad = good;
        bad[2] = char(bad[2] ^ 0x40);
        QCOMPARE(r.feed(bad + good).messages, QList<QByteArray>{"\x81\x05"});
        QCOMPARE(r.dropped(), 1);
    }

    void readerDropsOverlongFrames()
    {
        FrameReader r;
        QByteArray big(400, Qt::Uninitialized);
        for (char &c : big)
            c = char(QRandomGenerator::global()->bounded(256));
        const QByteArray longFrame = QByteArray(1, '\0') + cobsEncode(big) + QByteArray(1, '\0');
        QCOMPARE(r.feed(longFrame + encodeFrame("\x80")).messages, QList<QByteArray>{"\x80"});
        QCOMPARE(r.dropped(), 1);
    }

    void frameMatchesPythonTool()
    {
        // computed with the firmware repository's tools/protocol/mixeer/framing.py
        QCOMPARE(encodeFrame("\x83\x01\x01\x01").toHex(),  // HELLO [1, 1, 1]
                 QByteArray("000783010101d60400"));
        QCOMPARE(encodeFrame(QByteArray::fromHex("8403070019 0320")).toHex(),  // [3, 7, 0, 800]
                 QByteArray("0004840307061903209e0600"));
    }
};

QTEST_GUILESS_MAIN(TestFraming)
#include "tst_framing.moc"
