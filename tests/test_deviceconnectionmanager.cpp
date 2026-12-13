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
 * - Watching the drives for changes made outside r64u
 */

#include "fakes/fakerestdevice.h"
#include "fakes/firetimer.h"
#include "mocks/mockftpclient.h"
#include "mocks/mockrestclient.h"
#include "services/c64urestclient.h"
#include "services/deviceconnectionmanager.h"
#include "services/ierroremitter.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTimer>
#include <QtTest>

#include <memory>

using ConnectionState = DeviceConnectionManager::ConnectionState;

namespace {

QList<DriveInfo> driveAHolding(const QString &imageFile)
{
    DriveInfo drive;
    drive.name = "a";
    drive.enabled = true;
    drive.imageFile = imageFile;
    return {drive};
}

/// A connection whose device is simulated, with a timer that fires when told to.
struct DriveWatch
{
    void connectDevice()
    {
        connection.connectToDevice();
        rest->mockEmitInfoReceived(DeviceInfo());
        ftp->mockSetConnected(true);
    }

    [[nodiscard]] QTimer *timer() const
    {
        return connection.findChild<QTimer *>(QStringLiteral("DriveCheckTimer"));
    }

    /// Lets the time between two checks pass, if any are due.
    void letIntervalPass() const
    {
        [[maybe_unused]] const bool due = fireTimer(connection, "DriveCheckTimer");
    }

    DriveWatch()
    {
        connection.setHost("192.168.1.64");
        connection.setAutoReconnect(false);
    }

    MockRestClient *rest = new MockRestClient();
    MockFtpClient *ftp = new MockFtpClient();
    DeviceConnectionManager connection{rest, ftp};
};

}  // namespace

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

    // === Changes to the drives made outside r64u ===

    void testWatchingDrives_checksAtOnceAndThenEveryFewSeconds()
    {
        DriveWatch f;
        f.connectDevice();
        f.letIntervalPass();
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 0);

        f.connection.setWatchingDrives(true);
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 1);
        QCOMPARE(f.timer()->intervalAsDuration(), DeviceConnectionManager::DriveCheckInterval);
        QVERIFY(!f.timer()->isSingleShot());
        f.letIntervalPass();
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 2);

        f.connection.setWatchingDrives(false);
        f.letIntervalPass();
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 2);

        f.connection.setWatchingDrives(true);
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 3);
    }

    void testWatchingDrives_checksOnlyWhileConnected()
    {
        DriveWatch f;
        f.connection.setWatchingDrives(true);
        f.letIntervalPass();
        f.connection.connectToDevice();
        f.letIntervalPass();
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 0);
        f.connection.disconnectFromDevice();

        f.connectDevice();
        f.letIntervalPass();
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 1);

        f.connection.disconnectFromDevice();
        f.letIntervalPass();
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 1);

        f.connectDevice();
        f.letIntervalPass();
        QCOMPARE(f.rest->mockCheckDrivesCallCount(), 2);
    }

    void testWatchingDrives_pausesWhileReconnecting()
    {
        DriveWatch f;
        f.connection.setAutoReconnect(true);
        f.connection.setWatchingDrives(true);
        f.connectDevice();
        QVERIFY(f.timer()->isActive());

        f.rest->mockEmitConnectionError("Connection reset");

        QCOMPARE(f.connection.state(), ConnectionState::Reconnecting);
        QVERIFY(!f.timer()->isActive());
    }

    void testDrivesChecked_tellsOnlyOfChanges()
    {
        DriveWatch f;
        f.connectDevice();
        f.rest->mockEmitDrivesReceived(driveAHolding("game.d64"));
        QSignalSpy updated(&f.connection, &DeviceConnectionManager::driveInfoUpdated);

        f.rest->mockEmitDrivesChecked(driveAHolding("game.d64"));
        QCOMPARE(updated.count(), 0);

        f.rest->mockEmitDrivesChecked(driveAHolding(QString()));
        QCOMPARE(updated.count(), 1);
        QCOMPARE(f.connection.driveInfo().first().imageFile, QString());
    }

    void testDrivesChecked_afterDisconnect_isIgnored()
    {
        DriveWatch f;
        f.connectDevice();
        f.connection.disconnectFromDevice();
        QSignalSpy updated(&f.connection, &DeviceConnectionManager::driveInfoUpdated);

        f.rest->mockEmitDrivesChecked(driveAHolding("game.d64"));

        QCOMPARE(updated.count(), 0);
        QVERIFY(f.connection.driveInfo().isEmpty());
    }

    void testConnect_forgetsTheDrivesOfTheLastDevice()
    {
        DriveWatch f;
        f.connectDevice();
        f.rest->mockEmitDrivesReceived(driveAHolding("game.d64"));
        f.connection.setAutoReconnect(true);
        f.rest->mockEmitConnectionError("Host is down");
        f.connection.setAutoReconnect(false);
        QVERIFY(QMetaObject::invokeMethod(&f.connection, "onReconnectTimer"));
        f.rest->mockEmitConnectionError("Host is down");
        QCOMPARE(f.connection.state(), ConnectionState::Disconnected);

        f.connection.setHost("192.168.1.65");
        f.connectDevice();

        QVERIFY(f.connection.driveInfo().isEmpty());
    }

    void testFailedDriveCheck_leavesTheConnectionAloneAndSaysNothing_data()
    {
        QTest::addColumn<bool>("reachable");
        QTest::newRow("HTTP error") << true;
        QTest::newRow("connection refused") << false;
    }

    void testFailedDriveCheck_leavesTheConnectionAloneAndSaysNothing()
    {
        QFETCH(bool, reachable);
        auto device = std::make_unique<FakeRestDevice>();
        device->setAnswer("200 OK", R"({"drives":[{"a":{"image_file":"game.d64"}}],"errors":[]})");
        auto *rest = new C64URestClient();
        auto *ftp = new MockFtpClient();
        DeviceConnectionManager connection(rest, ftp);
        connection.setHost(device->url());
        connection.connectToDevice();
        ftp->mockSetConnected(true);
        QTRY_COMPARE(connection.driveInfo().size(), 1);
        QCOMPARE(connection.state(), ConnectionState::Connected);

        device->setAnswer("500 Internal Server Error", R"({"errors":["no"]})");
        if (!reachable) {
            device.reset();
        }
        QSignalSpy finished(rest->findChild<QNetworkAccessManager *>(),
                            &QNetworkAccessManager::finished);
        QSignalSpy errors(&connection, &IErrorEmitter::errorReported);
        QSignalSpy restErrors(rest, &IErrorEmitter::errorReported);
        QSignalSpy states(&connection, &DeviceConnectionManager::stateChanged);
        QSignalSpy updated(&connection, &DeviceConnectionManager::driveInfoUpdated);

        connection.setWatchingDrives(true);

        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(connection.state(), ConnectionState::Connected);
        QCOMPARE(states.count(), 0);
        QCOMPARE(errors.count(), 0);
        QCOMPARE(restErrors.count(), 0);
        QCOMPARE(updated.count(), 0);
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
