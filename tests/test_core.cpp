#include "core/DataBus.h"
#include "core/RingBuffer.h"
#include "decoders/AsciiKvDecoder.h"
#include "decoders/BinaryFrameDecoder.h"
#include "decoders/JsonDecoder.h"
#include "transports/TransportManager.h"

#include <QSignalSpy>
#include <QtTest>
#include <cmath>
#include <cstring>

using namespace emb;

class EmbCoreTest : public QObject {
    Q_OBJECT

private slots:
    void testSpscRingBuffer() {
        SpscRingBuffer<int, 8> rb;
        for (int i = 0; i < 7; ++i) {
            QVERIFY(rb.push(i * 10));
        }
        QVERIFY(!rb.push(999)); // capacity-1 full
        QCOMPARE(rb.size(), std::size_t{7});

        for (int i = 0; i < 7; ++i) {
            int val = -1;
            QVERIFY(rb.pop(val));
            QCOMPARE(val, i * 10);
        }
        int dummy = 0;
        QVERIFY(!rb.pop(dummy));
    }

    void testChannelRingBufferDecimation() {
        ChannelRingBuffer buf(1024);
        for (int i = 0; i < 500; ++i) {
            const double t = i * 0.01;
            const double y = (i == 250) ? 42.0 : std::sin(t);
            buf.push(t, y);
        }
        const auto snap = buf.snapshot(50, 0.0);
        QVERIFY(snap.size() <= 50);
        QVERIFY(!snap.empty());

        // Min-max decimation must preserve the 42.0 transient spike!
        bool foundSpike = false;
        for (const auto &p : snap) {
            if (qFuzzyCompare(p.value, 42.0)) {
                foundSpike = true;
                break;
            }
        }
        QVERIFY(foundSpike);
    }

    void testAsciiKvDecoder() {
        AsciiKvDecoder dec;
        // Split a single line across two transport chunks
        auto s1 = dec.feed("Roll = 1.25 Pitch = ", 1.0);
        QVERIFY(s1.empty());
        auto s2 = dec.feed("-4.5\n10.0, 20.5\n", 1.1);
        QCOMPARE(s2.size(), std::size_t{4});
        QCOMPARE(s2[0].label, QStringLiteral("Roll"));
        QCOMPARE(s2[0].value, 1.25);
        QCOMPARE(s2[1].label, QStringLiteral("Pitch"));
        QCOMPARE(s2[1].value, -4.5);
        QCOMPARE(s2[2].label, QStringLiteral("Ch0"));
        QCOMPARE(s2[2].value, 10.0);
        QCOMPARE(s2[3].label, QStringLiteral("Ch1"));
        QCOMPARE(s2[3].value, 20.5);
    }

    void testJsonDecoder() {
        JsonDecoder dec;
        const QByteArray payload = R"({"imu":{"ax":0.5,"ay":-0.25},"ok":true,"arr":[3,4]})";
        const auto samples = dec.feed(payload, 2.0);
        QCOMPARE(samples.size(), std::size_t{5});

        QHash<QString, double> map;
        for (const auto &s : samples) {
            map.insert(s.label, s.value);
        }
        QCOMPARE(map.value(QStringLiteral("imu.ax")), 0.5);
        QCOMPARE(map.value(QStringLiteral("imu.ay")), -0.25);
        QCOMPARE(map.value(QStringLiteral("ok")), 1.0);
        QCOMPARE(map.value(QStringLiteral("arr[0]")), 3.0);
        QCOMPARE(map.value(QStringLiteral("arr[1]")), 4.0);
    }

    void testBinaryFrameDecoderWithNoiseAndSplit() {
        BinaryFrameDecoder dec;
        QByteArray payload(8, Qt::Uninitialized);
        const float f0 = 3.14159f;
        const float f1 = -2.5f;
        std::memcpy(payload.data(), &f0, 4);
        std::memcpy(payload.data() + 4, &f1, 4);

        const QByteArray frame0 = BinaryFrameDecoder::buildFrame(BinaryFrameDecoder::kMsgFloat32, 10, payload);
        const QByteArray frame2 = BinaryFrameDecoder::buildFrame(BinaryFrameDecoder::kMsgFloat32, 12, payload); // skipped seq 11

        QByteArray stream;
        stream.append("\x00\xFF\x13"); // leading garbage
        stream.append(frame0);
        stream.append(frame2);

        // Feed in two partial chunks
        auto out1 = dec.feed(stream.left(9), 3.0);
        auto out2 = dec.feed(stream.mid(9), 3.1);
        out1.insert(out1.end(), out2.begin(), out2.end());

        QCOMPARE(dec.validFrames(), std::uint64_t{2});
        QCOMPARE(dec.droppedSeqCount(), std::uint64_t{1});
        QCOMPARE(out1.size(), std::size_t{4});
        QVERIFY(std::abs(out1[0].value - 3.14159) < 1e-4);
        QVERIFY(std::abs(out1[1].value - (-2.5)) < 1e-4);
    }

    void testUdpLoopbackThroughTransportManagerAndDataBus() {
        DataBus bus;
        TransportManager mgr(&bus);

        TransportConfig rxCfg;
        rxCfg.id = QStringLiteral("udp_rx");
        rxCfg.kind = TransportKind::Udp;
        rxCfg.bindAddress = QStringLiteral("127.0.0.1");
        rxCfg.localPort = 45678;
        rxCfg.host = QStringLiteral("127.0.0.1");
        rxCfg.remotePort = 45678;
        rxCfg.decoder = DecoderType::AsciiKvCsv;

        QSignalSpy addedSpy(&bus, &DataBus::channelAdded);
        mgr.startTransport(rxCfg);
        QTest::qWait(150);

        mgr.sendToTransport(QStringLiteral("udp_rx"), "Temp=27.5 Humidity=61.2\n");
        QVERIFY(addedSpy.wait(1000) || bus.channelUris().size() >= 2);
        QTest::qWait(100);

        QVERIFY(bus.hasChannel(QStringLiteral("udp://udp_rx/Temp")));
        QVERIFY(bus.hasChannel(QStringLiteral("udp://udp_rx/Humidity")));
        QCOMPARE(bus.channelStats(QStringLiteral("udp://udp_rx/Temp")).latestValue, 27.5);
        QCOMPARE(bus.channelStats(QStringLiteral("udp://udp_rx/Humidity")).latestValue, 61.2);
        mgr.stopAll();
    }
};

QTEST_MAIN(EmbCoreTest)
#include "test_core.moc"
