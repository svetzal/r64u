#include "fakes/fakerestdevice.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QtTest>

// Use angle brackets to force include path search order
#include <services/c64urestclient.h>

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
};

QTEST_MAIN(TestC64URestClient)
#include "test_c64urestclient.moc"
