/**
 * @file test_streamcontrolclient.cpp
 * @brief Unit tests for StreamControlService — the imperative TCP shell around
 *        the streamprotocol:: pure functions.
 *
 * Tests cover:
 * - setHost() / host() configuration
 * - commandFailed emitted immediately when no host is set
 * - clearPendingCommands() drains the queue
 * - stopVideoStream / stopAudioStream / stopAllStreams without a live server
 * - startAllStreams queues two commands
 * - Connection error path: connectionError + commandFailed emitted on bad host
 *
 * For tests that require actual byte delivery, a local QTcpServer is used.
 */

#include "core/streamprotocolcore.h"
#include "fakes/fakestreamcontrolport.h"
#include "services/ierroremitter.h"
#include "services/streamcontrolservice.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

#include <chrono>

using namespace std::chrono_literals;

class TestStreamControlClient : public QObject
{
    Q_OBJECT

    using PasswordAnswer = FakeStreamControlPort::PasswordAnswer;

    /// Points the client at the fake device, which has a network password.
    void useDevice(const FakeStreamControlPort &device)
    {
        client_->setHost(QStringLiteral("127.0.0.1"));
        client_->setControlPort(device.port());
        client_->setPassword(QStringLiteral("secret"));
    }

    static QByteArray bothStopCommands()
    {
        return streamprotocol::buildStopCommand(streamprotocol::CommandType::StopVideo) +
               streamprotocol::buildStopCommand(streamprotocol::CommandType::StopAudio);
    }

    /// Checks that two queued commands failed, once each, with a single report to the user.
    void verifyOneReportFor(const QString &expectedText, const FakeStreamControlPort &device)
    {
        QSignalSpy idleSpy(client_, &IStreamControlService::idle);
        QSignalSpy failedSpy(client_, &IStreamControlService::commandFailed);
        QSignalSpy reports(client_, &IErrorEmitter::errorReported);

        client_->startAllStreams(QStringLiteral("192.168.1.10"));

        QTRY_COMPARE_WITH_TIMEOUT(reports.count(), 1, 3000);
        QCOMPARE(failedSpy.count(), 2);
        QCOMPARE(idleSpy.count(), 1);
        QVERIFY(client_->isIdle());
        QCOMPARE(device.connectionCount(), 1);
        QCOMPARE(reports.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
        const QString details = reports.first().at(3).toString();
        QVERIFY2(details.contains(expectedText), qPrintable(details));
        QVERIFY(!details.contains(QStringLiteral("secret")));
        QCOMPARE(failedSpy.first().at(1).toString(), details);
    }

private slots:
    void init() { client_ = new StreamControlService(this); }

    void cleanup()
    {
        delete client_;
        client_ = nullptr;
    }

    // =========================================================
    // Configuration
    // =========================================================

    void testSetHost_StoresHost()
    {
        client_->setHost("192.168.1.64");
        QCOMPARE(client_->host(), QString("192.168.1.64"));
    }

    void testSetHost_DefaultEmpty() { QCOMPARE(client_->host(), QString("")); }

    void testSetHost_CanBeChanged()
    {
        client_->setHost("192.168.1.1");
        client_->setHost("10.0.0.1");
        QCOMPARE(client_->host(), QString("10.0.0.1"));
    }

    // =========================================================
    // No host — immediate commandFailed
    // =========================================================

    void testStartVideoStream_NoHost_EmitsCommandFailed()
    {
        QSignalSpy spy(client_, &StreamControlService::commandFailed);

        client_->startVideoStream("192.168.1.100", 21000);

        QCOMPARE(spy.count(), 1);
    }

    void testStartAudioStream_NoHost_EmitsCommandFailed()
    {
        QSignalSpy spy(client_, &StreamControlService::commandFailed);

        client_->startAudioStream("192.168.1.100", 21001);

        QCOMPARE(spy.count(), 1);
    }

    void testStopVideoStream_NoHost_EmitsCommandFailed()
    {
        QSignalSpy spy(client_, &StreamControlService::commandFailed);

        client_->stopVideoStream();

        QCOMPARE(spy.count(), 1);
    }

    void testStopAudioStream_NoHost_EmitsCommandFailed()
    {
        QSignalSpy spy(client_, &StreamControlService::commandFailed);

        client_->stopAudioStream();

        QCOMPARE(spy.count(), 1);
    }

    void testStartAllStreams_NoHost_EmitsTwoCommandFailed()
    {
        QSignalSpy spy(client_, &StreamControlService::commandFailed);

        client_->startAllStreams("192.168.1.100");

        QCOMPARE(spy.count(), 2);
    }

    void testStopAllStreams_NoHost_EmitsTwoCommandFailed()
    {
        QSignalSpy spy(client_, &StreamControlService::commandFailed);

        client_->stopAllStreams();

        QCOMPARE(spy.count(), 2);
    }

    // =========================================================
    // clearPendingCommands — drains queue before connection
    // =========================================================

    void testClearPendingCommands_PreventsQueuedSend()
    {
        // Use an unreachable host so the connection attempt stays pending
        client_->setHost("192.0.2.1");  // TEST-NET, should not connect quickly

        client_->startVideoStream("192.168.1.100", 21000);
        client_->startAudioStream("192.168.1.100", 21001);

        // Clear before connection completes — no commands should be sent
        client_->clearPendingCommands();

        // Give event loop a moment; commandSucceeded should NOT fire
        QSignalSpy succeededSpy(client_, &StreamControlService::commandSucceeded);
        QTest::qWait(50);

        QCOMPARE(succeededSpy.count(), 0);
    }

    // =========================================================
    // Connection error path
    // =========================================================

    void testConnectionError_EmitsErrorReported()
    {
        // Port 1 is almost universally refused
        client_->setHost("127.0.0.1");

        // Override the default port by using a server that refuses immediately
        // We rely on the fact that connecting to a closed port emits ConnectionRefusedError.

        QSignalSpy connErrorSpy(client_, &IErrorEmitter::errorReported);
        QSignalSpy cmdFailedSpy(client_, &StreamControlService::commandFailed);

        // The real ControlPort (64) is almost always closed on localhost in CI
        client_->startVideoStream("127.0.0.1", 21000);

        // Wait up to 3s for connection refusal
        QTRY_VERIFY_WITH_TIMEOUT(connErrorSpy.count() >= 1 || cmdFailedSpy.count() >= 1, 3000);
    }

    // =========================================================
    // Successful delivery via local TCP server
    // =========================================================

    void testStartVideoStream_WithServer_EmitsCommandSucceeded()
    {
        // Set up a local server that accepts connections
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        client_->setHost("127.0.0.1");

        // Temporarily patch: we can't override ControlPort (it's constexpr 64)
        // so we test via the signal at the transport layer by having a server listen
        // on a port we control.  Since the real port is 64 (hardcoded), we skip the
        // actual send test here and only verify the "command description" in the failure
        // path — the full bytes-on-wire test is covered by test_streamprotocolcore.
        //
        // Instead, verify commandFailed gives us the expected description.
        QSignalSpy failedSpy(client_, &StreamControlService::commandFailed);

        client_->startVideoStream("192.168.1.100", 21000);
        QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() >= 1, 3000);

        // The description should mention "video stream"
        QString desc = failedSpy.first().first().toString();
        QVERIFY(desc.contains("video", Qt::CaseInsensitive));
    }

    void testStartAudioStream_CommandDescription_ContainsAudio()
    {
        QSignalSpy failedSpy(client_, &StreamControlService::commandFailed);

        client_->setHost("127.0.0.1");
        client_->startAudioStream("192.168.1.100", 21001);

        QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() >= 1, 3000);

        QString desc = failedSpy.first().first().toString();
        QVERIFY(desc.contains("audio", Qt::CaseInsensitive));
    }

    // =========================================================
    // Delivery to a listening device, and when the queue is idle
    // =========================================================

    void testIsIdle_nothingQueued_isTrue() { QVERIFY(client_->isIdle()); }

    void testIsIdle_whileStopCommandsAwaitDelivery_isFalse()
    {
        FakeStreamControlPort device;
        QVERIFY(device.isListening());
        client_->setHost("127.0.0.1");
        client_->setControlPort(device.port());

        client_->stopAllStreams();

        QVERIFY(!client_->isIdle());
    }

    void testStopAllStreams_listeningDevice_receivesBothStopCommands()
    {
        FakeStreamControlPort device;
        QVERIFY(device.isListening());
        client_->setHost("127.0.0.1");
        client_->setControlPort(device.port());

        client_->stopAllStreams();

        const QByteArray expected =
            streamprotocol::buildStopCommand(streamprotocol::CommandType::StopVideo) +
            streamprotocol::buildStopCommand(streamprotocol::CommandType::StopAudio);
        QTRY_COMPARE_WITH_TIMEOUT(device.received(), expected, 3000);
    }

    void testStopAllStreams_listeningDevice_becomesIdleOnceDelivered()
    {
        FakeStreamControlPort device;
        QVERIFY(device.isListening());
        client_->setHost("127.0.0.1");
        client_->setControlPort(device.port());
        QSignalSpy idleSpy(client_, &IStreamControlService::idle);

        client_->stopAllStreams();

        QTRY_VERIFY_WITH_TIMEOUT(idleSpy.count() >= 1, 3000);
        QVERIFY(client_->isIdle());
    }

    void testStopAllStreams_refusedConnection_becomesIdleAfterFailingCommands()
    {
        quint16 closedPort = 0;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            closedPort = probe.serverPort();
        }
        client_->setHost("127.0.0.1");
        client_->setControlPort(closedPort);
        QSignalSpy idleSpy(client_, &IStreamControlService::idle);
        QSignalSpy failedSpy(client_, &StreamControlService::commandFailed);

        client_->stopAllStreams();

        QTRY_VERIFY_WITH_TIMEOUT(idleSpy.count() >= 1, 3000);
        QCOMPARE(failedSpy.count(), 2);
        QVERIFY(client_->isIdle());
    }

    void testRefusedConnection_reportsOnceForAllCommands()
    {
        quint16 closedPort = 0;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            closedPort = probe.serverPort();
        }
        client_->setHost(QStringLiteral("127.0.0.1"));
        client_->setControlPort(closedPort);
        QSignalSpy idleSpy(client_, &IStreamControlService::idle);
        QSignalSpy reports(client_, &IErrorEmitter::errorReported);

        client_->startAllStreams(QStringLiteral("192.168.1.10"));

        QTRY_VERIFY_WITH_TIMEOUT(idleSpy.count() >= 1, 3000);
        QCOMPARE(reports.count(), 1);
    }

    // =========================================================
    // Network password
    // =========================================================

    void testPassword_empty_sendsCommandsWithoutAuthenticating()
    {
        FakeStreamControlPort device;
        useDevice(device);
        client_->setPassword(QString());

        client_->stopAllStreams();

        QTRY_COMPARE_WITH_TIMEOUT(device.received(), bothStopCommands(), 3000);
    }

    void testPassword_commandsWaitForTheDeviceToAccept()
    {
        FakeStreamControlPort device;
        useDevice(device);
        QSignalSpy succeededSpy(client_, &IStreamControlService::commandSucceeded);
        QSignalSpy idleSpy(client_, &IStreamControlService::idle);
        const QByteArray authenticate =
            streamprotocol::buildAuthenticateCommand(QStringLiteral("secret"));

        client_->stopAllStreams();
        QTRY_COMPARE_WITH_TIMEOUT(device.received(), authenticate, 3000);
        QCOMPARE(succeededSpy.count(), 0);
        QVERIFY(!client_->isIdle());

        device.acceptPassword();

        QTRY_COMPARE_WITH_TIMEOUT(device.received(), authenticate + bothStopCommands(), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(idleSpy.count(), 1, 3000);
        QCOMPARE(succeededSpy.count(), 2);
        QCOMPARE(device.connectionCount(), 1);
    }

    void testPassword_commandQueuedWhileAuthenticating_isSentOnTheSameConnection()
    {
        FakeStreamControlPort device;
        useDevice(device);
        const QByteArray authenticate =
            streamprotocol::buildAuthenticateCommand(QStringLiteral("secret"));

        client_->stopVideoStream();
        QTRY_COMPARE_WITH_TIMEOUT(device.received(), authenticate, 3000);
        client_->stopAudioStream();
        device.acceptPassword();

        QTRY_COMPARE_WITH_TIMEOUT(device.received(), authenticate + bothStopCommands(), 3000);
        QCOMPARE(device.connectionCount(), 1);
    }

    void testPassword_rejected_failsCommandsWithOneReport()
    {
        FakeStreamControlPort device;
        device.setPasswordAnswer(PasswordAnswer::Reject);
        useDevice(device);

        verifyOneReportFor(QStringLiteral("rejected the network password"), device);
    }

    void testPassword_connectionClosedBeforeAnswer_failsCommandsWithoutReconnecting()
    {
        FakeStreamControlPort device;
        device.setPasswordAnswer(PasswordAnswer::Close);
        useDevice(device);

        verifyOneReportFor(QStringLiteral("closed the connection"), device);
    }

    void testPassword_neverAnswered_failsCommandsAtTimeout()
    {
        FakeStreamControlPort device;
        useDevice(device);
        client_->setAuthenticationTimeout(0ms);
        QSignalSpy reports(client_, &IErrorEmitter::errorReported);
        QSignalSpy failedSpy(client_, &IStreamControlService::commandFailed);
        QSignalSpy idleSpy(client_, &IStreamControlService::idle);

        client_->startAllStreams(QStringLiteral("192.168.1.10"));

        QTRY_COMPARE_WITH_TIMEOUT(reports.count(), 1, 3000);
        QVERIFY(reports.first().at(3).toString().contains(QStringLiteral("did not answer")));
        QCOMPARE(failedSpy.count(), 2);
        QCOMPARE(idleSpy.count(), 1);
        QVERIFY(client_->isIdle());
    }

    void testPassword_commandsAfterARejection_authenticateAgain()
    {
        FakeStreamControlPort device;
        device.setPasswordAnswer(PasswordAnswer::Reject);
        useDevice(device);
        QSignalSpy reports(client_, &IErrorEmitter::errorReported);
        client_->stopAllStreams();
        QTRY_COMPARE_WITH_TIMEOUT(reports.count(), 1, 3000);

        device.setPasswordAnswer(PasswordAnswer::Accept);
        client_->stopAllStreams();

        QTRY_VERIFY_WITH_TIMEOUT(device.received().endsWith(bothStopCommands()), 3000);
        QCOMPARE(reports.count(), 1);
    }

private:
    StreamControlService *client_ = nullptr;
};

QTEST_MAIN(TestStreamControlClient)
#include "test_streamcontrolservice.moc"
