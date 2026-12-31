#include "core/DataBus.h"
#include "core/EmbeddedControlProtocol.h"
#include "decoders/BinaryFrameDecoder.h"
#include "nodes/NodeGraph.h"
#include "transports/MqttClient.h"
#include "transports/NetworkFinder.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

using namespace emb;

class EmbMqttAndNodesTest : public QObject {
    Q_OBJECT

private slots:
    void testMqttClientRoundTripAgainstLoopbackBroker() {
        QTcpServer mockBroker;
        QVERIFY(mockBroker.listen(QHostAddress::LocalHost, 0));
        const quint16 port = mockBroker.serverPort();

        QByteArray brokerReceived;
        connect(&mockBroker, &QTcpServer::newConnection, this, [&]() {
            QTcpSocket *srvSock = mockBroker.nextPendingConnection();
            connect(srvSock, &QTcpSocket::readyRead, srvSock, [srvSock, &brokerReceived]() {
                const QByteArray chunk = srvSock->readAll();
                brokerReceived.append(chunk);
                if (!chunk.isEmpty()) {
                    const quint8 type = (static_cast<quint8>(chunk[0]) >> 4) & 0x0F;
                    if (type == 1) { // CONNECT -> send CONNACK (0x20, 0x02, 0x00, 0x00)
                        srvSock->write(QByteArray("\x20\x02\x00\x00", 4));
                    } else if (type == 8) { // SUBSCRIBE -> push a PUBLISH packet back!
                        const QByteArray topic = "sensor/imu";
                        const QByteArray payload = "{\"roll\":12.5}";
                        QByteArray body;
                        body.append(static_cast<char>(0));
                        body.append(static_cast<char>(topic.size()));
                        body.append(topic);
                        body.append(payload);
                        QByteArray pub;
                        pub.append(static_cast<char>(0x30)); // PUBLISH QoS 0
                        pub.append(static_cast<char>(body.size()));
                        pub.append(body);
                        srvSock->write(pub);
                    }
                }
            });
        });

        MqttClient client;
        QSignalSpy connSpy(&client, &MqttClient::connected);
        QSignalSpy msgSpy(&client, &MqttClient::messageReceived);

        MqttConnectOptions opts;
        opts.host = QStringLiteral("127.0.0.1");
        opts.port = port;
        opts.clientId = QStringLiteral("test_client");
        client.connectToBroker(opts);

        QVERIFY(connSpy.wait(1500));
        QVERIFY(client.isConnected());

        client.subscribe(QStringLiteral("sensor/#"), 0);
        QVERIFY(msgSpy.wait(1500));
        QCOMPARE(msgSpy.at(0).at(0).toString(), QStringLiteral("sensor/imu"));
        QCOMPARE(msgSpy.at(0).at(1).toByteArray(), QByteArray("{\"roll\":12.5}"));

        client.disconnectFromBroker();
    }

    void testNodeFlowEngineWithJsScriptAndDataBus() {
        DataBus bus;
        bus.publishSample(QStringLiteral("serial://ttyUSB0/x"), 1.0, 3.0);

        FlowEngine flow(&bus, nullptr, nullptr);
        const QString nIn = flow.addNode(QStringLiteral("DataBusIn"), 0, 0,
                                         {{QStringLiteral("channel"), QStringLiteral("serial://ttyUSB0/x")}});
        const QString nJs = flow.addNode(QStringLiteral("JsScript"), 100, 0,
                                         {{QStringLiteral("code"), QStringLiteral("return x * x + 1.0;")}});
        const QString nOut = flow.addNode(QStringLiteral("DataBusOut"), 200, 0,
                                          {{QStringLiteral("channel"), QStringLiteral("flow://y")}});
        flow.addEdge(nIn, nJs);
        flow.addEdge(nJs, nOut);

        flow.step(1.0);
        QVERIFY(bus.hasChannel(QStringLiteral("flow://y")));
        QCOMPARE(bus.channelStats(QStringLiteral("flow://y")).latestValue, 10.0); // 3^2 + 1 = 10

        // Serialization round-trip
        const QJsonObject saved = flow.toJson();
        FlowEngine restored(&bus, nullptr, nullptr);
        restored.fromJson(saved);
        QCOMPARE(restored.nodes().size(), 3);
        QCOMPARE(restored.edges().size(), 2);
    }

    void testEmbeddedControlProtocolAndMdnsQuery() {
        const QByteArray firJson = EmbeddedControlProtocol::makeFirFilterJson(0, 16000.0, {0.25, 0.5, 0.25});
        const auto doc = QJsonDocument::fromJson(firJson);
        QVERIFY(doc.isObject());
        QCOMPARE(doc.object().value(QStringLiteral("cmd")).toString(), QStringLiteral("filter.set"));

        const QByteArray firBin = EmbeddedControlProtocol::makeFirFilterBinary(7, 0, {0.25f, 0.5f, 0.25f});
        QCOMPARE(static_cast<std::uint8_t>(firBin[0]), BinaryFrameDecoder::kSync0);
        QCOMPARE(static_cast<std::uint8_t>(firBin[1]), BinaryFrameDecoder::kSync1);

        const QByteArray mdnsQuery = NetworkFinder::buildMdnsPtrQuery(QStringLiteral("_mqtt._tcp.local"));
        QVERIFY(mdnsQuery.size() > 20);
        QVERIFY(mdnsQuery.contains("_mqtt"));
    }

    void testEigenMatrixAndDspFlowNodes() {
        DataBus bus;
        FlowEngine flow(&bus, nullptr, nullptr);

        // MatrixInvTrans determinant test: det([[4,1],[2,3]]) = 12 - 2 = 10
        const QString nDet = flow.addNode(QStringLiteral("MatrixInvTrans"), 0, 0,
                                          {{QStringLiteral("op"), QStringLiteral("det")},
                                           {QStringLiteral("matrix"), QStringLiteral("4,1;2,3")}});
        // MatrixMul test: [[2,0],[0,3]] * [3,4] = [6,12], norm = sqrt(180)
        const QString nMul = flow.addNode(QStringLiteral("MatrixMul"), 0, 100,
                                          {{QStringLiteral("matrix"), QStringLiteral("2,0;0,3")},
                                           {QStringLiteral("vector"), QStringLiteral("3,4")}});
        // MovingAvg test fed by constant Inject(5.0)
        const QString nInj = flow.addNode(QStringLiteral("Inject"), 0, 200,
                                          {{QStringLiteral("payload"), 5.0}});
        const QString nMa = flow.addNode(QStringLiteral("MovingAvg"), 150, 200,
                                         {{QStringLiteral("window"), 4}});
        flow.addEdge(nInj, nMa);

        flow.step(0.1);
        QVERIFY(std::abs(flow.findNode(nDet)->lastValue - 10.0) < 1e-6);
        QVERIFY(std::abs(flow.findNode(nMul)->lastValue - std::sqrt(180.0)) < 1e-6);
        QVERIFY(std::abs(flow.findNode(nMa)->lastValue - 5.0) < 1e-6);
    }
};

QTEST_MAIN(EmbMqttAndNodesTest)
#include "test_mqtt_nodes.moc"
