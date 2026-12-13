#include "fakes/fakerestdevice.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTcpServer>
#include <QtTest>

// Use angle brackets to force include path search order
#include <services/c64urestclient.h>

using Kind = c64inputcore::InputEvent::Kind;

class TestC64URestClient : public QObject
{
    Q_OBJECT

private:
    C64URestClient *client;

private slots:
    void init() { client = new C64URestClient(); }

    void cleanup()
    {
        delete client;
        client = nullptr;
    }

    // === Initial State Tests ===

    void testInitialState_HostIsEmpty() { QCOMPARE(client->host(), QString("")); }

    void testInitialState_HasNoPassword() { QVERIFY(!client->hasPassword()); }

    // === setHost() Normalization Tests ===

    void testSetHost_BareHostname_AddsHttpScheme()
    {
        client->setHost("192.168.1.64");
        QCOMPARE(client->host(), QString("http://192.168.1.64"));
    }

    void testSetHost_AlreadyHasHttp_NotDoubled()
    {
        client->setHost("http://192.168.1.64");
        QCOMPARE(client->host(), QString("http://192.168.1.64"));
    }

    void testSetHost_AlreadyHasHttps_Unchanged()
    {
        client->setHost("https://192.168.1.64");
        QCOMPARE(client->host(), QString("https://192.168.1.64"));
    }

    void testSetHost_TrailingSlash_IsStripped()
    {
        client->setHost("192.168.1.64/");
        QCOMPARE(client->host(), QString("http://192.168.1.64"));
    }

    void testSetHost_HttpWithTrailingSlash_SlashStripped()
    {
        client->setHost("http://192.168.1.64/");
        QCOMPARE(client->host(), QString("http://192.168.1.64"));
    }

    void testSetHost_MultipleCallsOverwritePreviousValue()
    {
        client->setHost("192.168.1.1");
        QCOMPARE(client->host(), QString("http://192.168.1.1"));

        client->setHost("10.0.0.1");
        QCOMPARE(client->host(), QString("http://10.0.0.1"));
    }

    // === Password State Tests ===

    void testSetPassword_NonEmpty_HasPasswordTrue()
    {
        client->setPassword("secret");
        QVERIFY(client->hasPassword());
    }

    void testSetPassword_Empty_HasPasswordFalse()
    {
        client->setPassword("secret");
        client->setPassword("");
        QVERIFY(!client->hasPassword());
    }

    // === Streams ===

    void testStartStream_requestsTheStreamAndReportsAcceptanceWithoutChatter()
    {
        FakeRestDevice device;
        client->setHost(device.url());
        client->setPassword("secret");
        QSignalSpy started(client, &IRestClient::streamStarted);
        QSignalSpy succeeded(client, &IRestClient::operationSucceeded);

        client->startStream(DeviceStream::Video, "192.168.1.10:21000");

        QTRY_COMPARE(started.count(), 1);
        QCOMPARE(started.first().first().value<DeviceStream>(), DeviceStream::Video);
        QCOMPARE(device.requestLines(),
                 QByteArrayList{"PUT /v1/streams/video:start?ip=192.168.1.10:21000 HTTP/1.1"});
        QVERIFY(device.lastHead().toLower().contains("x-password: secret"));
        QCOMPARE(succeeded.count(), 0);
    }

    void testStartStream_refused_givesTheDevicesWordsToTheRequesterOnly()
    {
        FakeRestDevice device;
        device.setAnswer("404 Not Found", R"({"errors":["Network Host Resolve Error"]})");
        client->setHost(device.url());
        QSignalSpy startFailed(client, &IRestClient::streamStartFailed);
        QSignalSpy operationFailed(client, &IRestClient::operationFailed);
        QSignalSpy reports(client, &IErrorEmitter::errorReported);

        client->startStream(DeviceStream::Audio, "192.168.1.10:21001");

        QTRY_COMPARE(startFailed.count(), 1);
        QCOMPARE(startFailed.first().at(0).value<DeviceStream>(), DeviceStream::Audio);
        QCOMPARE(startFailed.first().at(1).toString(), QString("Network Host Resolve Error"));
        QCOMPARE(operationFailed.count(), 0);
        QCOMPARE(reports.count(), 0);
    }

    void testStartStream_acceptedWithErrors_isAFailure()
    {
        FakeRestDevice device;
        device.setAnswer("200 OK", R"({"errors":["No Operational Network Interface"]})");
        client->setHost(device.url());
        QSignalSpy startFailed(client, &IRestClient::streamStartFailed);

        client->startStream(DeviceStream::Video, "192.168.1.10:21000");

        QTRY_COMPARE(startFailed.count(), 1);
        QCOMPARE(startFailed.first().at(1).toString(), QString("No Operational Network Interface"));
    }

    void testGetInfo_replacesOneStillUnanswered_withoutReportingTheOldOne()
    {
        // As when the user leaves an address that does not answer for one that does
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost, 0));
        FakeRestDevice device;
        device.setAnswer("200 OK", R"({"product":"Ultimate 64","errors":[]})");
        QSignalSpy infoReceived(client, &IRestClient::infoReceived);
        QSignalSpy connectionErrors(client, &IRestClient::connectionError);
        QSignalSpy failures(client, &IRestClient::operationFailed);

        client->setHost(QStringLiteral("127.0.0.1:%1").arg(silent.serverPort()));
        client->getInfo();
        QTRY_VERIFY(silent.hasPendingConnections());
        const QTcpSocket *unanswered = silent.nextPendingConnection();

        client->setHost(device.url());
        client->getInfo();

        QTRY_COMPARE(infoReceived.count(), 1);
        QTRY_COMPARE(unanswered->state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(connectionErrors.count(), 0);
        QCOMPARE(failures.count(), 0);
    }

    void testConnectionError_isLeftToTheConnectionManagerToReport()
    {
        QSignalSpy reports(client, &IErrorEmitter::errorReported);

        emit client->connectionError("Connection refused");

        QCOMPARE(reports.count(), 0);
    }

    void testStartStream_unreachableDevice_isNotAConnectionError()
    {
        quint16 closedPort = 0;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            closedPort = probe.serverPort();
        }
        client->setHost(QString("http://127.0.0.1:%1").arg(closedPort));
        QSignalSpy startFailed(client, &IRestClient::streamStartFailed);
        QSignalSpy connectionErrors(client, &IRestClient::connectionError);

        client->startStream(DeviceStream::Video, "192.168.1.10:21000");

        QTRY_COMPARE(startFailed.count(), 1);
        QVERIFY(!startFailed.first().at(1).toString().isEmpty());
        QCOMPARE(connectionErrors.count(), 0);
    }

    void testStopStream_answersOnTheStreamSignals()
    {
        FakeRestDevice device;
        client->setHost(device.url());
        QSignalSpy stopped(client, &IRestClient::streamStopped);
        QSignalSpy stopFailed(client, &IRestClient::streamStopFailed);
        QSignalSpy succeeded(client, &IRestClient::operationSucceeded);
        QSignalSpy reports(client, &IErrorEmitter::errorReported);

        client->stopStream(DeviceStream::Audio);
        QTRY_COMPARE(stopped.count(), 1);
        QCOMPARE(device.requestLines(), QByteArrayList{"PUT /v1/streams/audio:stop HTTP/1.1"});

        device.setAnswer("500 Internal Server Error", R"({"errors":["no"]})");
        client->stopStream(DeviceStream::Audio);
        QTRY_COMPARE(stopFailed.count(), 1);
        QCOMPARE(succeeded.count(), 0);
        QCOMPARE(reports.count(), 0);
    }

    void testStopStream_afterHostChange_goesToTheDeviceThatIsStreaming()
    {
        FakeRestDevice streaming;
        FakeRestDevice other;
        client->setHost(streaming.url());
        client->setPassword("secret");
        QSignalSpy started(client, &IRestClient::streamStarted);
        QSignalSpy stopped(client, &IRestClient::streamStopped);
        client->startStream(DeviceStream::Video, "192.168.1.10:21000");
        QTRY_COMPARE(started.count(), 1);

        client->setHost(other.url());
        client->setPassword("other");
        client->stopStream(DeviceStream::Video);

        QTRY_COMPARE(stopped.count(), 1);
        QCOMPARE(other.requestLines(), QByteArrayList());
        QCOMPARE(streaming.requestLines().last(),
                 QByteArray("PUT /v1/streams/video:stop HTTP/1.1"));
        QVERIFY(streaming.lastHead().toLower().contains("x-password: secret"));
    }

    // === Input events ===

    void testSendInputEvents_postsTheEventsAsPlainJson()
    {
        FakeRestDevice device;
        client->setHost(device.url());
        client->setPassword("secret");
        QSignalSpy sent(client, &IRestClient::inputEventsSent);
        QSignalSpy succeeded(client, &IRestClient::operationSucceeded);

        client->sendInputEvents({{Kind::Press, "left_shift"}, {Kind::Press, "a"}});

        QTRY_COMPARE(sent.count(), 1);
        QCOMPARE(device.requestLines(), QByteArrayList{"POST /v1/machine:input HTTP/1.1"});
        const QByteArray head = device.lastHead().toLower() + "\r\n";
        QVERIFY(head.contains("\r\ncontent-type: application/json\r\n"));
        QVERIFY(head.contains("x-password: secret"));
        const QByteArray expected =
            R"({"events":[{"kind":"keyboard","inputs":["left_shift"],"transition":"press"},
                          {"kind":"keyboard","inputs":["a"],"transition":"press"}]})";
        QCOMPARE(QJsonDocument::fromJson(device.lastBody()), QJsonDocument::fromJson(expected));
        QCOMPARE(succeeded.count(), 0);
    }

    void testSendInputEvents_withoutTheCommand_isUnsupported_data()
    {
        QTest::addColumn<QByteArray>("status");
        QTest::newRow("older firmware") << QByteArray("404 Not Found");
        QTest::newRow("cartridge") << QByteArray("501 Not Implemented");
    }

    void testSendInputEvents_withoutTheCommand_isUnsupported()
    {
        QFETCH(QByteArray, status);
        FakeRestDevice device;
        device.setAnswer(status, R"({"errors":["no such thing"]})");
        client->setHost(device.url());
        QSignalSpy unsupported(client, &IRestClient::inputEventsUnsupported);
        QSignalSpy failed(client, &IRestClient::inputEventsFailed);
        QSignalSpy operationFailed(client, &IRestClient::operationFailed);

        client->sendInputEvents({{Kind::Press, "a"}});

        QTRY_COMPARE(unsupported.count(), 1);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(operationFailed.count(), 0);
    }

    void testSendInputEvents_refused_givesTheDevicesWordsToTheRequesterOnly()
    {
        FakeRestDevice device;
        device.setAnswer("400 Bad Request", R"({"errors":["events[0]: unknown input"]})");
        client->setHost(device.url());
        QSignalSpy failed(client, &IRestClient::inputEventsFailed);
        QSignalSpy unsupported(client, &IRestClient::inputEventsUnsupported);
        QSignalSpy operationFailed(client, &IRestClient::operationFailed);
        QSignalSpy reports(client, &IErrorEmitter::errorReported);

        client->sendInputEvents({{Kind::Press, "a"}});

        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed.first().first().toString(), QString("events[0]: unknown input"));
        QCOMPARE(unsupported.count(), 0);
        QCOMPARE(operationFailed.count(), 0);
        QCOMPARE(reports.count(), 0);
    }

    void testSendInputEvents_unreachableDevice_isNotAConnectionError()
    {
        quint16 closedPort = 0;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            closedPort = probe.serverPort();
        }
        client->setHost(QString("http://127.0.0.1:%1").arg(closedPort));
        QSignalSpy failed(client, &IRestClient::inputEventsFailed);
        QSignalSpy connectionErrors(client, &IRestClient::connectionError);

        client->sendInputEvents({{Kind::Press, "a"}});

        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(connectionErrors.count(), 0);
    }

    void testSendInputEvents_afterHostChange_releasesOnTheDeviceThatHoldsTheKeys()
    {
        FakeRestDevice holding;
        FakeRestDevice other;
        client->setHost(holding.url());
        client->setPassword("secret");
        QSignalSpy sent(client, &IRestClient::inputEventsSent);
        client->sendInputEvents({{Kind::Press, "a"}});
        QTRY_COMPARE(sent.count(), 1);

        client->setHost(other.url());
        client->setPassword("other");
        client->sendInputEvents({{Kind::Release, "a"}});
        QTRY_COMPARE(sent.count(), 2);
        QCOMPARE(holding.requestLines().size(), 2);
        QVERIFY(holding.lastHead().toLower().contains("x-password: secret"));
        QCOMPARE(other.requestLines(), QByteArrayList());

        client->sendInputEvents({{Kind::Press, "b"}});
        QTRY_COMPARE(sent.count(), 3);
        QCOMPARE(other.requestLines().size(), 1);
        QVERIFY(other.lastHead().toLower().contains("x-password: other"));
    }

    void testSendInputEvents_afterPasswordChange_releasesWithTheNewPassword()
    {
        FakeRestDevice device;
        client->setHost(device.url());
        client->setPassword("wrong");
        QSignalSpy sent(client, &IRestClient::inputEventsSent);
        client->sendInputEvents({{Kind::Press, "a"}});
        QTRY_COMPARE(sent.count(), 1);

        client->setPassword("right");
        client->sendInputEvents({c64inputcore::InputEvent{}});

        QTRY_COMPARE(sent.count(), 2);
        QVERIFY(device.lastHead().toLower().contains("x-password: right"));
    }
};

QTEST_MAIN(TestC64URestClient)
#include "test_c64urestclient.moc"
