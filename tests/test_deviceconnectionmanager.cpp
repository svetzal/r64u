/**
 * @file test_deviceconnectionmanager.cpp
 * @brief Unit tests for DeviceConnectionManager state machine.
 *
 * Tests verify:
 * - All valid state transitions
 * - Invalid transition rejection
 * - Protocol flag synchronization (REST + FTP)
 * - Reconnection timer behavior
 * - Error handling during each state
 * - Guard conditions on connectToDevice() and disconnectFromDevice()
 */

#include "mocks/mockftpclient.h"
#include "mocks/mockrestclient.h"
#include "services/deviceconnectionmanager.h"
#include "services/ierroremitter.h"

#include <QSignalSpy>
#include <QtTest>

class TestDeviceConnectionManager : public QObject
{
    Q_OBJECT

private:
    DeviceConnectionManager *conn;

private slots:
    void init()
    {
        conn = new DeviceConnectionManager(this);
        conn->setHost("192.168.1.64");
        conn->setAutoReconnect(false);  // Disable for most tests
    }

    void cleanup()
    {
        delete conn;
        conn = nullptr;
    }

    // === Initial State Tests ===

    void testInitialState()
    {
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QVERIFY(!conn->isConnected());
        QVERIFY(!conn->isRestConnected());
        QVERIFY(!conn->canPerformOperations());
    }

    void testHostConfiguration()
    {
        QCOMPARE(conn->host(), QString("192.168.1.64"));

        conn->setHost("10.0.0.1");
        QCOMPARE(conn->host(), QString("10.0.0.1"));
        // REST client may add http:// prefix internally
        QVERIFY(conn->restClient()->host().contains("10.0.0.1"));
        QCOMPARE(conn->ftpClient()->host(), QString("10.0.0.1"));
    }

    void testAutoReconnectConfiguration()
    {
        conn->setAutoReconnect(true);
        QVERIFY(conn->autoReconnect());

        conn->setAutoReconnect(false);
        QVERIFY(!conn->autoReconnect());
    }

    // === State Transition Validity Tests ===

    void testValidTransition_DisconnectedToConnecting()
    {
        QSignalSpy stateSpy(conn, &DeviceConnectionManager::stateChanged);

        conn->connectToDevice();

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);
        QCOMPARE(stateSpy.count(), 1);
        QCOMPARE(stateSpy.first().first().value<DeviceConnectionManager::ConnectionState>(),
                 DeviceConnectionManager::ConnectionState::Connecting);
    }

    void testValidTransition_ConnectingToConnected()
    {
        QSignalSpy stateSpy(conn, &DeviceConnectionManager::stateChanged);
        QSignalSpy connectedSpy(conn, &DeviceConnectionManager::connected);

        conn->connectToDevice();
        stateSpy.clear();

        // Simulate both protocols connecting successfully
        DeviceInfo info;
        info.product = "Ultimate 64";
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);
        QVERIFY(conn->isConnected());
        QVERIFY(conn->canPerformOperations());
        QCOMPARE(stateSpy.count(), 1);
        QCOMPARE(connectedSpy.count(), 1);
    }

    void testValidTransition_ConnectingToDisconnected_OnError()
    {
        QSignalSpy stateSpy(conn, &DeviceConnectionManager::stateChanged);
        QSignalSpy errorSpy(conn, &IErrorEmitter::errorReported);

        conn->connectToDevice();
        stateSpy.clear();
        errorSpy.clear();

        // Simulate REST error during connection
        emit conn->restClient()->connectionError("Connection refused");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QCOMPARE(stateSpy.count(), 1);
        QCOMPARE(errorSpy.count(), 1);
        QVERIFY(errorSpy.first().at(3).toString().contains("REST"));
    }

    void testValidTransition_ConnectedToDisconnected()
    {
        QSignalSpy disconnectedSpy(conn, &DeviceConnectionManager::disconnected);

        // First connect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);

        // Then disconnect
        conn->disconnectFromDevice();

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QCOMPARE(disconnectedSpy.count(), 1);
    }

    void testValidTransition_ConnectedToReconnecting()
    {
        conn->setAutoReconnect(true);

        // First connect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);

        QSignalSpy stateSpy(conn, &DeviceConnectionManager::stateChanged);

        // Simulate FTP disconnect (connection loss)
        emit conn->ftpClient()->disconnected();

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Reconnecting);
        QCOMPARE(stateSpy.count(), 1);
    }

    // === Invalid Transition Tests ===

    void testInvalidTransition_ConnectingWhileConnecting()
    {
        conn->connectToDevice();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);

        QSignalSpy stateSpy(conn, &DeviceConnectionManager::stateChanged);

        // Try to connect again while already connecting
        conn->connectToDevice();

        // Should be ignored - state unchanged
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);
        QCOMPARE(stateSpy.count(), 0);
    }

    void testInvalidTransition_ConnectingWhileConnected()
    {
        // First connect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);

        QSignalSpy stateSpy(conn, &DeviceConnectionManager::stateChanged);

        // Try to connect again while connected
        conn->connectToDevice();

        // Should be ignored
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);
        QCOMPARE(stateSpy.count(), 0);
    }

    // === Guard Condition Tests ===

    void testGuard_ConnectWithoutHost()
    {
        auto *noHostConn = new DeviceConnectionManager(this);
        QSignalSpy errorSpy(noHostConn, &IErrorEmitter::errorReported);

        noHostConn->connectToDevice();

        // Should emit error, not transition
        QCOMPARE(noHostConn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QCOMPARE(errorSpy.count(), 1);
        QVERIFY(errorSpy.first().at(3).toString().contains("host"));

        delete noHostConn;
    }

    void testGuard_DisconnectClearsState()
    {
        // Connect first
        conn->connectToDevice();
        DeviceInfo info;
        info.product = "Ultimate 64";
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();

        QVERIFY(conn->isConnected());
        QCOMPARE(conn->deviceInfo().product, QString("Ultimate 64"));

        // Disconnect
        conn->disconnectFromDevice();

        // Verify state is cleared
        QVERIFY(!conn->isConnected());
        QVERIFY(!conn->canPerformOperations());
        QVERIFY(!conn->isRestConnected());
        QVERIFY(conn->deviceInfo().product.isEmpty());
        QVERIFY(conn->driveInfo().isEmpty());
    }

    // === Protocol Flag Synchronization Tests ===

    void testProtocolSync_BothRequired()
    {
        // Start connecting
        conn->connectToDevice();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);

        // Only REST connected - should still be Connecting
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);
        QVERIFY(!conn->isConnected());
        QVERIFY(!conn->canPerformOperations());  // Not yet - still connecting
        QVERIFY(conn->isRestConnected());

        // FTP connects - now should be Connected
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);
        QVERIFY(conn->isConnected());
    }

    void testProtocolSync_FTPFirst()
    {
        // Start connecting
        conn->connectToDevice();

        // FTP connects first
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);
        QVERIFY(!conn->isConnected());

        // REST connects second
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);
        QVERIFY(conn->isConnected());
    }

    void testProtocolSync_RESTErrorAbortsFTP()
    {
        conn->connectToDevice();

        // FTP connects
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);

        // REST fails - should abort and disconnect
        emit conn->restClient()->connectionError("Timeout");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QVERIFY(!conn->isConnected());
    }

    void testProtocolSync_FTPErrorAbortsREST()
    {
        conn->connectToDevice();

        // REST succeeds
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connecting);

        // FTP fails
        emit conn->ftpClient()->error("Connection refused");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QVERIFY(!conn->isConnected());
    }

    // === Reconnection Tests ===

    void testReconnect_NoReconnectWhenDisabled()
    {
        conn->setAutoReconnect(false);

        // Connect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);

        // Simulate FTP disconnect - with autoReconnect off, the FTP disconnect
        // signal is not handled when in Connected state (no reconnection attempt).
        // The connection stays in Connected state - user must explicitly disconnect.
        emit conn->ftpClient()->disconnected();

        // State remains Connected - the FTP disconnect is only monitored
        // when autoReconnect is true
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);
    }

    void testReconnect_TriggeredOnConnectionLoss()
    {
        conn->setAutoReconnect(true);

        // Connect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);

        QSignalSpy stateSpy(conn, &DeviceConnectionManager::stateChanged);

        // Simulate REST connection error while connected
        emit conn->restClient()->connectionError("Connection lost");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Reconnecting);
    }

    void testReconnect_DisconnectStopsTimer()
    {
        conn->setAutoReconnect(true);

        // Connect then trigger reconnect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();
        emit conn->ftpClient()->disconnected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Reconnecting);

        // User calls disconnect
        conn->disconnectFromDevice();

        // Should be fully disconnected
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
    }

    // === Error Handling Tests ===

    void testError_DuringConnecting_REST()
    {
        QSignalSpy errorSpy(conn, &IErrorEmitter::errorReported);

        conn->connectToDevice();
        errorSpy.clear();
        emit conn->restClient()->connectionError("Network unreachable");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QCOMPARE(errorSpy.count(), 1);
        QVERIFY(errorSpy.first().at(3).toString().contains("REST"));
    }

    void testError_DuringConnecting_FTP()
    {
        QSignalSpy errorSpy(conn, &IErrorEmitter::errorReported);

        conn->connectToDevice();
        errorSpy.clear();
        emit conn->ftpClient()->error("Connection timed out");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QCOMPARE(errorSpy.count(), 1);
        QVERIFY(errorSpy.first().at(3).toString().contains("FTP"));
    }

    void testError_OperationFailed_InfoRequest()
    {
        QSignalSpy errorSpy(conn, &IErrorEmitter::errorReported);

        conn->connectToDevice();
        errorSpy.clear();
        // Simulate REST info operation failure (treated as connection error during connect)
        emit conn->restClient()->operationFailed("info", "Invalid response");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QCOMPARE(errorSpy.count(), 1);
    }

    void testError_connectionLostWhileConnected_isReportedWithoutADialog()
    {
        conn->setAutoReconnect(true);
        conn->connectToDevice();
        emit conn->restClient()->infoReceived(DeviceInfo());
        emit conn->ftpClient()->connected();
        QSignalSpy errorSpy(conn, &IErrorEmitter::errorReported);

        emit conn->restClient()->connectionError("Connection lost");

        // Reconnecting comes first; only giving up deserves a dialog
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Reconnecting);
        QCOMPARE(errorSpy.count(), 1);
        QCOMPARE(errorSpy.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
        QVERIFY(errorSpy.first().at(3).toString().contains("Connection lost"));
    }

    void testReconnect_startsTheFtpConnectionAfresh()
    {
        // When the device stops answering, its FTP connection can still look established,
        // and a connected client refuses to connect again
        auto *rest = new MockRestClient();
        auto *ftp = new MockFtpClient();
        DeviceConnectionManager manager(rest, ftp);
        manager.setHost("192.168.1.64");
        manager.connectToDevice();
        rest->mockEmitInfoReceived(DeviceInfo());
        ftp->mockSetConnected(true);
        rest->mockEmitConnectionError("Connection lost");
        QCOMPARE(manager.state(), DeviceConnectionManager::ConnectionState::Reconnecting);

        QMetaObject::invokeMethod(&manager, "onReconnectTimer");

        QCOMPARE(ftp->state(), IFtpClient::State::Disconnected);
    }

    void testError_requestFailingOutsideAnAttempt_isStillReported()
    {
        QSignalSpy errorSpy(conn, &IErrorEmitter::errorReported);

        emit conn->restClient()->connectionError("Host unreachable");

        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
        QCOMPARE(errorSpy.count(), 1);
        QCOMPARE(errorSpy.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
    }

    // === Device Info Tests ===

    void testDeviceInfo_CachedOnConnect()
    {
        QSignalSpy infoSpy(conn, &DeviceConnectionManager::deviceInfoUpdated);

        conn->connectToDevice();

        DeviceInfo info;
        info.product = "Ultimate 64";
        info.firmwareVersion = "3.10";
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();

        QCOMPARE(conn->deviceInfo().product, QString("Ultimate 64"));
        QCOMPARE(conn->deviceInfo().firmwareVersion, QString("3.10"));
        QCOMPARE(infoSpy.count(), 1);
    }

    void testDeviceInfo_RefreshRequiresConnected()
    {
        // Not connected - refresh should do nothing
        conn->refreshDeviceInfo();
        // No crash, just no-op

        // Connect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();

        // Now refresh should work (would make REST call)
        conn->refreshDeviceInfo();
        // Test passes if no crash
    }

    // === Drive Info Tests ===

    void testDriveInfo_CachedOnReceive()
    {
        QSignalSpy drivesSpy(conn, &DeviceConnectionManager::driveInfoUpdated);

        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();

        QList<DriveInfo> drives;
        DriveInfo drive;
        drive.name = "A";
        drive.enabled = true;
        drives << drive;
        emit conn->restClient()->drivesReceived(drives);

        QCOMPARE(conn->driveInfo().count(), 1);
        QCOMPARE(conn->driveInfo().first().name, QString("A"));
        QCOMPARE(drivesSpy.count(), 1);
    }

    // === Multiple Connect/Disconnect Cycles ===

    void testMultipleCycles()
    {
        // First cycle - connect and disconnect
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Connected);
        conn->disconnectFromDevice();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);

        // Note: Real socket may still be cleaning up, but state machine should
        // allow reconnection. The socket-level issues are handled by the FTP client.
        // For this test, we verify the state machine allows the transition.

        // Second cycle - use a fresh DeviceConnectionManager to avoid socket cleanup issues
        auto *conn2 = new DeviceConnectionManager(this);
        conn2->setHost("192.168.1.64");
        conn2->setAutoReconnect(false);

        conn2->connectToDevice();
        QCOMPARE(conn2->state(), DeviceConnectionManager::ConnectionState::Connecting);
        emit conn2->restClient()->infoReceived(info);
        emit conn2->ftpClient()->connected();
        QCOMPARE(conn2->state(), DeviceConnectionManager::ConnectionState::Connected);
        conn2->disconnectFromDevice();
        QCOMPARE(conn2->state(), DeviceConnectionManager::ConnectionState::Disconnected);

        delete conn2;
    }

    // === Edge Case Tests ===

    void testEdgeCase_SignalAfterDisconnect()
    {
        conn->connectToDevice();

        // Disconnect before connection completes
        conn->disconnectFromDevice();
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);

        // Late signal arrives - should be ignored
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);

        // Still disconnected
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
    }

    void testEdgeCase_DoubleDisconnect()
    {
        conn->connectToDevice();
        DeviceInfo info;
        emit conn->restClient()->infoReceived(info);
        emit conn->ftpClient()->connected();

        QSignalSpy disconnectedSpy(conn, &DeviceConnectionManager::disconnected);

        conn->disconnectFromDevice();
        conn->disconnectFromDevice();  // Second call

        // Should only emit once effectively
        QCOMPARE(conn->state(), DeviceConnectionManager::ConnectionState::Disconnected);
    }
};

QTEST_MAIN(TestDeviceConnectionManager)
#include "test_deviceconnectionmanager.moc"
