#include <mixeer/messages.hpp>

#include <QCborArray>
#include <QCborValue>
#include <QTest>

using namespace mixeer;

namespace {
QByteArray cbor(const QCborArray &a) { return a.toCborValue().toCbor(); }
}  // namespace

class TestMessages : public QObject {
    Q_OBJECT
private slots:
    void encodesRequests()
    {
        QCOMPARE(encodeHello(1).toHex(), QByteArray("83010101"));
        QCOMPARE(encodeGetState(2).toHex(), QByteArray("820202"));
        QCOMPARE(encodeSetValue(7, 0, 800).toHex(), QByteArray("8403070019" "0320"));
        QCOMPARE(encodeSetMute(4, 3, true).toHex(), QByteArray("84040403f5"));
        QCOMPARE(encodeCalibrate(5, std::nullopt).toHex(), QByteArray("830505f6"));
        QCOMPARE(encodeCalibrate(5, 2).toHex(), QByteArray("83050502"));
        QCOMPARE(encodeForgetCalibration(300).toHex(), QByteArray("820619012c"));
    }

    void decodesInfo()
    {
        const auto m = decodeDeviceMessage(
            cbor({32, 1, 1, "esp32-wroom-32", QCborArray{0, 0, 0, 0, 1, 1}, 1023}));
        QVERIFY(m);
        const auto *r = std::get_if<InfoReply>(&*m);
        QVERIFY(r);
        QCOMPARE(r->id, RequestId(1));
        QCOMPARE(r->info.board, QStringLiteral("esp32-wroom-32"));
        QCOMPARE(r->info.kinds.size(), 6);
        QCOMPARE(r->info.kinds.at(4), ChannelKind::Encoder);
        QCOMPARE(r->info.maxValue, 1023);
    }

    void decodesState()
    {
        const auto m = decodeDeviceMessage(
            cbor({33, 2, QCborArray{QCborArray{512, false, 1}, QCborArray{0, true, 2}}}));
        QVERIFY(m);
        const auto *r = std::get_if<StateReply>(&*m);
        QVERIFY(r);
        QCOMPARE(r->channels.size(), 2);
        QCOMPARE(r->channels.at(0), (ChannelState{512, false, ChannelStatus::InUse}));
        QCOMPARE(r->channels.at(1), (ChannelState{0, true, ChannelStatus::NotConnected}));
    }

    void decodesAckAndNotifications()
    {
        auto ack = decodeDeviceMessage(cbor({34, 3, 2}));
        QVERIFY(ack && std::holds_alternative<AckReply>(*ack));
        QCOMPARE(std::get<AckReply>(*ack).result, AckResult::ChannelNotInUse);

        auto value = decodeDeviceMessage(cbor({64, 4, 336}));
        QVERIFY(value && std::holds_alternative<ValueNote>(*value));
        QCOMPARE(std::get<ValueNote>(*value).value, 336);

        auto mute = decodeDeviceMessage(cbor({65, 6, true}));
        QVERIFY(mute && std::get<MuteNote>(*mute).muted);

        auto ch = decodeDeviceMessage(cbor({66, 1, 3}));
        QVERIFY(ch);
        QCOMPARE(std::get<ChannelNote>(*ch).status, ChannelStatus::CalibrationFailed);

        auto fault = decodeDeviceMessage(cbor({67, true}));
        QVERIFY(fault && std::get<FaultNote>(*fault).active);
    }

    void ignoresTrailingFields()
    {
        auto m = decodeDeviceMessage(cbor({64, 1, 10, "future", 42}));
        QVERIFY(m && std::holds_alternative<ValueNote>(*m));
    }

    void unknownTypes()
    {
        QVERIFY(!decodeDeviceMessage(cbor({90, 1})));  // unknown notification: ignored
        auto r = decodeDeviceMessage(cbor({40, 9}));   // unknown reply: still ends request 9
        QVERIFY(r && std::holds_alternative<OtherReply>(*r));
        QCOMPARE(std::get<OtherReply>(*r).id, RequestId(9));
    }

    void rejectsMalformed()
    {
        QVERIFY(!decodeDeviceMessage(QByteArray::fromHex("ff")));
        QVERIFY(!decodeDeviceMessage(QCborValue(5).toCbor()));
        QVERIFY(!decodeDeviceMessage(cbor({})));
        QVERIFY(!decodeDeviceMessage(cbor({32, 1, 1})));                 // short INFO
        QVERIFY(!decodeDeviceMessage(cbor({33, 1, QCborArray{QCborArray{1, 2, 3}}})));  // bad muted
        QVERIFY(!decodeDeviceMessage(cbor({34, 70000, 0})));             // id out of range
        QVERIFY(!decodeDeviceMessage(cbor({65, 1, 1})));                 // muted not bool
    }
};

QTEST_GUILESS_MAIN(TestMessages)
#include "tst_messages.moc"
