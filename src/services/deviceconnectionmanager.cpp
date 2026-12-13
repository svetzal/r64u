#include "deviceconnectionmanager.h"

#include "c64uftpclient.h"
#include "c64urestclient.h"
#include "ierroremitter.h"

#include "utils/logging.h"

DeviceConnectionManager::DeviceConnectionManager(QObject *parent)
    : DeviceConnectionManager(new C64URestClient(nullptr), new C64UFtpClient(nullptr), parent)
{
}

DeviceConnectionManager::DeviceConnectionManager(IRestClient *restClient, IFtpClient *ftpClient,
                                                 QObject *parent)
    : IErrorEmitter(parent), restClient_(restClient), ftpClient_(ftpClient),
      reconnectTimer_(new QTimer(this)), driveCheckTimer_(new QTimer(this))
{
    restClient_->setParent(this);
    ftpClient_->setParent(this);
    setupConnections();
}

void DeviceConnectionManager::setupConnections()
{
    connect(restClient_, &IRestClient::infoReceived, this,
            &DeviceConnectionManager::onRestInfoReceived);
    connect(restClient_, &IRestClient::drivesReceived, this,
            &DeviceConnectionManager::onRestDrivesReceived);
    connect(restClient_, &IRestClient::connectionError, this,
            &DeviceConnectionManager::onRestConnectionError);
    connect(restClient_, &IRestClient::operationFailed, this,
            &DeviceConnectionManager::onRestOperationFailed);

    connect(ftpClient_, &IFtpClient::connected, this, &DeviceConnectionManager::onFtpConnected);
    connect(ftpClient_, &IFtpClient::disconnected, this,
            &DeviceConnectionManager::onFtpDisconnected);
    connect(ftpClient_, &IFtpClient::error, this, &DeviceConnectionManager::onFtpError);

    connect(restClient_, &IRestClient::drivesChecked, this,
            &DeviceConnectionManager::onDrivesChecked);
    driveCheckTimer_->setObjectName(QStringLiteral("DriveCheckTimer"));
    driveCheckTimer_->setInterval(DriveCheckInterval);
    connect(driveCheckTimer_, &QTimer::timeout, restClient_, &IRestClient::checkDrives);
    connect(this, &DeviceConnectionManager::stateChanged, this,
            &DeviceConnectionManager::updateDriveCheckTimer);

    reconnectTimer_->setSingleShot(true);
    connect(reconnectTimer_, &QTimer::timeout, this, &DeviceConnectionManager::onReconnectTimer);
}

DeviceConnectionManager::~DeviceConnectionManager() = default;

bool DeviceConnectionManager::isValidTransition(ConnectionState from, ConnectionState to)
{
    // Same state is always valid (no-op)
    if (from == to) {
        return true;
    }

    switch (from) {
    case ConnectionState::Disconnected:
        // Can only start connecting from disconnected
        return to == ConnectionState::Connecting;

    case ConnectionState::Connecting:
        // From connecting: can succeed, fail, or start reconnecting
        return to == ConnectionState::Connected || to == ConnectionState::Disconnected ||
               to == ConnectionState::Reconnecting;

    case ConnectionState::Connected:
        // From connected: can disconnect or start reconnecting
        return to == ConnectionState::Disconnected || to == ConnectionState::Reconnecting;

    case ConnectionState::Reconnecting:
        // From reconnecting: can succeed, give up, or retry (via Connecting)
        return to == ConnectionState::Connected || to == ConnectionState::Disconnected ||
               to == ConnectionState::Connecting;
    }

    return false;
}

bool DeviceConnectionManager::tryTransitionTo(ConnectionState newState)
{
    if (!isValidTransition(state_, newState)) {
        qCWarning(LogDevice) << "DeviceConnectionManager: Invalid state transition from"
                             << static_cast<int>(state_) << "to" << static_cast<int>(newState);
        return false;
    }

    if (state_ != newState) {
        state_ = newState;
        emit stateChanged(newState);
    }
    return true;
}

void DeviceConnectionManager::resetProtocolFlags()
{
    connectingInProgress_ = false;
    restConnected_ = false;
    ftpConnected_ = false;
}

void DeviceConnectionManager::setHost(const QString &host)
{
    host_ = host;
    restClient_->setHost(host);
    ftpClient_->setHost(host);
}

void DeviceConnectionManager::setPassword(const QString &password)
{
    password_ = password;
    restClient_->setPassword(password);
    // FTP typically uses anonymous access on Ultimate devices
}

void DeviceConnectionManager::setAutoReconnect(bool enabled)
{
    autoReconnect_ = enabled;
    if (!enabled) {
        stopReconnect();
    }
}

void DeviceConnectionManager::connectToDevice()
{
    // Guard: only allow connecting from Disconnected state
    // Block during Connecting, Connected, and Reconnecting to prevent
    // multiple connection attempts in flight simultaneously
    if (state_ == ConnectionState::Connecting || state_ == ConnectionState::Connected ||
        state_ == ConnectionState::Reconnecting) {
        qCDebug(LogDevice) << "connectToDevice: skipped, already in state"
                           << static_cast<int>(state_);
        return;
    }

    if (host_.isEmpty()) {
        emit errorReported(ErrorCategory::Connection, ErrorSeverity::Critical,
                           tr("Connection Error"), tr("No host configured"));
        return;
    }

    stopReconnect();
    reconnectAttempts_ = 0;

    if (!tryTransitionTo(ConnectionState::Connecting)) {
        emit errorReported(ErrorCategory::Connection, ErrorSeverity::Critical,
                           tr("Connection Error"),
                           tr("Cannot start connection from current state"));
        return;
    }

    // Reset protocol flags atomically before starting connections
    resetProtocolFlags();
    connectingInProgress_ = true;
    driveInfo_.clear();  // it may be another device this time

    // Start REST connection by fetching device info
    restClient_->getInfo();

    // Start FTP connection
    ftpClient_->connectToHost();
}

void DeviceConnectionManager::disconnectFromDevice()
{
    stopReconnect();

    // Disconnect FTP first
    ftpClient_->disconnect();

    // Reset all protocol flags atomically
    resetProtocolFlags();
    deviceInfo_ = DeviceInfo();
    driveInfo_.clear();

    // Transition to disconnected (valid from any state)
    // Force the transition even if state machine disagrees, as this is user-initiated
    if (state_ != ConnectionState::Disconnected) {
        state_ = ConnectionState::Disconnected;
        emit stateChanged(ConnectionState::Disconnected);
    }
    emit disconnected();
}

void DeviceConnectionManager::refreshDeviceInfo()
{
    if (state_ == ConnectionState::Connected) {
        restClient_->getInfo();
    }
}

void DeviceConnectionManager::refreshDriveInfo()
{
    if (state_ == ConnectionState::Connected) {
        restClient_->getDrives();
    }
}

void DeviceConnectionManager::onRestInfoReceived(const DeviceInfo &info)
{
    deviceInfo_ = info;
    emit deviceInfoUpdated(info);

    if (connectingInProgress_) {
        restConnected_ = true;
        checkBothConnected();
    }

    // Also fetch drive info
    restClient_->getDrives();
}

void DeviceConnectionManager::onRestDrivesReceived(const QList<DriveInfo> &drives)
{
    driveInfo_ = drives;
    emit driveInfoUpdated(drives);
}

void DeviceConnectionManager::onDrivesChecked(const QList<DriveInfo> &drives)
{
    if (state_ == ConnectionState::Connected && drives != driveInfo_) {
        onRestDrivesReceived(drives);
    }
}

void DeviceConnectionManager::setWatchingDrives(bool watching)
{
    if (watchingDrives_ == watching) {
        return;
    }
    watchingDrives_ = watching;
    updateDriveCheckTimer();
    if (driveCheckTimer_->isActive()) {
        restClient_->checkDrives();
    }
}

void DeviceConnectionManager::updateDriveCheckTimer()
{
    // Connecting asks for the drives anyway, so the first check can wait for the timer
    if (watchingDrives_ && state_ == ConnectionState::Connected) {
        driveCheckTimer_->start();
    } else {
        driveCheckTimer_->stop();
    }
}

void DeviceConnectionManager::onRestConnectionError(const QString &error)
{
    if (connectingInProgress_) {
        // Guard: only handle if we're still in a connecting state
        if (state_ != ConnectionState::Connecting && state_ != ConnectionState::Reconnecting) {
            qCDebug(LogDevice) << "onRestConnectionError: ignoring, state is"
                               << static_cast<int>(state_);
            return;
        }

        resetProtocolFlags();
        ftpClient_->disconnect();

        if (state_ == ConnectionState::Reconnecting) {
            // Continue reconnection attempts
            startReconnect();
        } else {
            // Initial connection failed
            tryTransitionTo(ConnectionState::Disconnected);
            emit errorReported(ErrorCategory::Connection, ErrorSeverity::Critical,
                               tr("Connection Error"), tr("REST connection failed: %1").arg(error));
        }
        return;
    }

    if (state_ == ConnectionState::Connected && autoReconnect_) {
        // Connection lost, try to reconnect
        if (tryTransitionTo(ConnectionState::Reconnecting)) {
            startReconnect();
        }
    }
    emit errorReported(ErrorCategory::Connection, ErrorSeverity::Warning, tr("Connection Error"),
                       error);
}

void DeviceConnectionManager::onRestOperationFailed(const QString &operation, const QString &error)
{
    // If this was the initial info request during connection
    if (connectingInProgress_ && operation == "info") {
        onRestConnectionError(error);
    }
}

void DeviceConnectionManager::onFtpConnected()
{
    if (connectingInProgress_) {
        ftpConnected_ = true;
        checkBothConnected();
    }
}

void DeviceConnectionManager::onFtpDisconnected()
{
    if (state_ == ConnectionState::Connected && autoReconnect_) {
        if (tryTransitionTo(ConnectionState::Reconnecting)) {
            startReconnect();
        }
    }
}

void DeviceConnectionManager::onFtpError(const QString &message)
{
    if (connectingInProgress_) {
        // Guard: only handle if we're still in a connecting state
        if (state_ != ConnectionState::Connecting && state_ != ConnectionState::Reconnecting) {
            qCDebug(LogDevice) << "onFtpError: ignoring, state is" << static_cast<int>(state_);
            return;
        }

        resetProtocolFlags();

        if (state_ == ConnectionState::Reconnecting) {
            // Continue reconnection attempts
            startReconnect();
        } else {
            // Initial connection failed
            tryTransitionTo(ConnectionState::Disconnected);
            emit errorReported(ErrorCategory::Connection, ErrorSeverity::Critical,
                               tr("Connection Error"),
                               tr("FTP connection failed: %1").arg(message));
        }
    }
}

void DeviceConnectionManager::checkBothConnected()
{
    // Guard: only check if we're in a connecting state
    if (state_ != ConnectionState::Connecting && state_ != ConnectionState::Reconnecting) {
        qCDebug(LogDevice) << "checkBothConnected: skipped, state is" << static_cast<int>(state_);
        return;
    }

    if (restConnected_ && ftpConnected_) {
        connectingInProgress_ = false;
        reconnectAttempts_ = 0;
        if (tryTransitionTo(ConnectionState::Connected)) {
            emit connected();
        }
    }
}

void DeviceConnectionManager::startReconnect()
{
    if (!autoReconnect_) {
        tryTransitionTo(ConnectionState::Disconnected);
        return;
    }

    reconnectAttempts_++;

    if (reconnectAttempts_ > MaxReconnectAttempts) {
        tryTransitionTo(ConnectionState::Disconnected);
        emit errorReported(ErrorCategory::Connection, ErrorSeverity::Critical,
                           tr("Connection Error"),
                           tr("Failed to reconnect after %1 attempts").arg(MaxReconnectAttempts));
        return;
    }

    // Ensure we're in reconnecting state before starting timer
    if (state_ != ConnectionState::Reconnecting) {
        if (!tryTransitionTo(ConnectionState::Reconnecting)) {
            return;
        }
    }
    reconnectTimer_->start(ReconnectIntervalMs);
}

void DeviceConnectionManager::stopReconnect()
{
    reconnectTimer_->stop();
}

void DeviceConnectionManager::onReconnectTimer()
{
    // Guard: only attempt reconnect if still in reconnecting state
    if (state_ != ConnectionState::Reconnecting) {
        qCDebug(LogDevice) << "onReconnectTimer: skipped, state is" << static_cast<int>(state_);
        return;
    }

    // Reset protocol flags and start new connection attempt
    resetProtocolFlags();
    connectingInProgress_ = true;

    restClient_->getInfo();
    ftpClient_->disconnect();  // it can still look connected to a device that went away
    ftpClient_->connectToHost();
}
