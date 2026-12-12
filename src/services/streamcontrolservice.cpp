/**
 * @file streamcontrolservice.cpp
 * @brief Implementation of the stream control TCP client.
 */

#include "streamcontrolservice.h"

#include "utils/logging.h"

#include <QSignalBlocker>

#include <utility>

StreamControlService::StreamControlService(QObject *parent)
    : IStreamControlService(parent), socket_(new QTcpSocket(this)),
      authReplyTimer_(new QTimer(this))
{
    authReplyTimer_->setSingleShot(true);
    authReplyTimer_->setInterval(DefaultAuthenticationTimeout);

    connect(socket_, &QTcpSocket::connected, this, &StreamControlService::onSocketConnected);
    connect(socket_, &QTcpSocket::disconnected, this, &StreamControlService::onSocketDisconnected);
    connect(socket_, &QTcpSocket::errorOccurred, this, &StreamControlService::onSocketError);
    connect(socket_, &QTcpSocket::readyRead, this, &StreamControlService::onSocketReadyRead);
    connect(authReplyTimer_, &QTimer::timeout, this,
            &StreamControlService::onAuthenticationTimeout);
}

StreamControlService::~StreamControlService()
{
    if (socket_->state() != QAbstractSocket::UnconnectedState) {
        socket_->abort();
    }
}

void StreamControlService::setHost(const QString &host)
{
    LOG_VERBOSE() << "StreamControlService: setHost" << host;
    host_ = host;
}

void StreamControlService::startVideoStream(const QString &targetHost, quint16 targetPort,
                                            quint16 durationTicks)
{
    PendingCommand cmd;
    cmd.type = CommandType::StartVideo;
    cmd.description = QString("start video stream to %1:%2").arg(targetHost).arg(targetPort);
    cmd.data = streamprotocol::buildStartCommand(CommandType::StartVideo, targetHost, targetPort,
                                                 durationTicks);

    sendCommand(cmd);
}

void StreamControlService::startAudioStream(const QString &targetHost, quint16 targetPort,
                                            quint16 durationTicks)
{
    PendingCommand cmd;
    cmd.type = CommandType::StartAudio;
    cmd.description = QString("start audio stream to %1:%2").arg(targetHost).arg(targetPort);
    cmd.data = streamprotocol::buildStartCommand(CommandType::StartAudio, targetHost, targetPort,
                                                 durationTicks);

    sendCommand(cmd);
}

void StreamControlService::stopVideoStream()
{
    PendingCommand cmd;
    cmd.type = CommandType::StopVideo;
    cmd.description = "stop video stream";
    cmd.data = streamprotocol::buildStopCommand(CommandType::StopVideo);

    sendCommand(cmd);
}

void StreamControlService::stopAudioStream()
{
    PendingCommand cmd;
    cmd.type = CommandType::StopAudio;
    cmd.description = "stop audio stream";
    cmd.data = streamprotocol::buildStopCommand(CommandType::StopAudio);

    sendCommand(cmd);
}

void StreamControlService::startAllStreams(const QString &targetHost, quint16 videoPort,
                                           quint16 audioPort)
{
    startVideoStream(targetHost, videoPort);
    startAudioStream(targetHost, audioPort);
}

void StreamControlService::stopAllStreams()
{
    stopVideoStream();
    stopAudioStream();
}

void StreamControlService::clearPendingCommands()
{
    pendingCommands_.clear();
}

bool StreamControlService::isIdle() const
{
    return pendingCommands_.isEmpty() && socket_->state() == QAbstractSocket::UnconnectedState;
}

void StreamControlService::sendCommand(const PendingCommand &command)
{
    if (host_.isEmpty()) {
        const QString reason = tr("No host configured");
        emit commandFailed(command.description, reason);
        emit errorReported(ErrorCategory::Connection, ErrorSeverity::Warning, tr("Streaming Error"),
                           reason);
        return;
    }

    pendingCommands_.append(command);

    // If not already connecting/connected, initiate connection
    if (socket_->state() == QAbstractSocket::UnconnectedState && !connecting_) {
        connectAndSend();
    }
}

void StreamControlService::connectAndSend()
{
    if (pendingCommands_.isEmpty()) {
        return;
    }

    LOG_VERBOSE() << "StreamControlService: Connecting to" << host_ << "port" << controlPort_;
    connecting_ = true;
    socket_->connectToHost(host_, controlPort_);
}

void StreamControlService::onSocketConnected()
{
    // On some platforms (observed on macOS) a connection attempt to a closed
    // port can emit a spurious `connected` signal immediately followed by an
    // `errorOccurred(NetworkError)` for the same attempt. A genuine connection
    // always has a valid peer port; a spurious one reports peerPort() == 0.
    // Ignore the spurious signal here and let onSocketError() fail the
    // pending commands once the real error signal arrives.
    if (socket_->peerPort() == 0) {
        LOG_VERBOSE() << "StreamControlService: Ignoring spurious connected signal for" << host_
                      << "(no peer port)";
        return;
    }

    LOG_VERBOSE() << "StreamControlService: Connected to" << host_;
    connecting_ = false;

    if (password_.isEmpty()) {
        sendPendingAndClose();
    } else {
        authenticate();
    }
}

void StreamControlService::authenticate()
{
    LOG_VERBOSE() << "StreamControlService: Presenting the network password";
    authReplyTimer_->start();
    socket_->write(streamprotocol::buildAuthenticateCommand(password_));
}

void StreamControlService::onSocketReadyRead()
{
    if (!authReplyTimer_->isActive()) {
        return;  // Only the password is ever answered
    }

    char reply = 0;
    if (!socket_->getChar(&reply)) {
        return;
    }
    if (reply != streamprotocol::AuthenticationAccepted) {
        failAuthentication(tr("The device rejected the network password, so it ignored the stream "
                              "commands. Check the password in Preferences."));
        return;
    }

    authReplyTimer_->stop();
    sendPendingAndClose();
}

void StreamControlService::onAuthenticationTimeout()
{
    failAuthentication(tr("The device did not answer the network password in time."));
}

void StreamControlService::failAuthentication(const QString &reason)
{
    {
        // Settle quietly: the commands have not been failed yet
        const QSignalBlocker quiet(socket_);
        socket_->abort();
    }
    failPendingCommands(reason, ErrorSeverity::Warning, tr("Streaming Error"), reason);
}

void StreamControlService::sendPendingAndClose()
{
    const QString writeError = tr("Failed to write command data");
    bool writeFailed = false;

    while (!pendingCommands_.isEmpty()) {
        PendingCommand cmd = pendingCommands_.takeFirst();

        LOG_VERBOSE() << "StreamControlService: Sending command:" << cmd.description
                      << "data size:" << cmd.data.size() << "bytes";

        qint64 written = socket_->write(cmd.data);
        socket_->flush();

        if (written == cmd.data.size()) {
            LOG_VERBOSE() << "StreamControlService: Command sent successfully";
            emit commandSucceeded(cmd.description);
        } else {
            LOG_VERBOSE() << "StreamControlService: Failed to write command, wrote" << written
                          << "of" << cmd.data.size();
            writeFailed = true;
            emit commandFailed(cmd.description, writeError);
        }
    }

    // Close connection after sending (stream commands get no response)
    socket_->disconnectFromHost();

    if (writeFailed) {
        emit errorReported(ErrorCategory::Connection, ErrorSeverity::Warning, tr("Streaming Error"),
                           writeError);
    }
}

void StreamControlService::onSocketDisconnected()
{
    if (authReplyTimer_->isActive()) {
        // Reconnecting for the pending commands would only be refused again
        failAuthentication(
            tr("The device closed the connection before answering the network password."));
        return;
    }

    // If there are more pending commands, reconnect
    if (!pendingCommands_.isEmpty()) {
        connectAndSend();
        return;
    }
    emitIdleIfSettled();
}

void StreamControlService::emitIdleIfSettled()
{
    if (isIdle()) {
        emit idle();
    }
}

void StreamControlService::failPendingCommands(const QString &reason, ErrorSeverity severity,
                                               const QString &title, const QString &details)
{
    authReplyTimer_->stop();

    // Commands queued by a receiver of commandFailed are new requests, not part of this failure
    const QList<PendingCommand> failed = std::exchange(pendingCommands_, {});
    for (const PendingCommand &cmd : failed) {
        emit commandFailed(cmd.description, reason);
    }
    emitIdleIfSettled();

    // Last, because the report may open a modal dialog
    emit errorReported(ErrorCategory::Connection, severity, title, details);
}

void StreamControlService::onSocketError(QAbstractSocket::SocketError error)
{
    if (authReplyTimer_->isActive() && error == QAbstractSocket::RemoteHostClosedError) {
        return;  // onSocketDisconnected() follows and knows what this means
    }

    LOG_VERBOSE() << "StreamControlService: Socket error connecting to" << host_ << "port"
                  << controlPort_ << "- error code:" << error << socket_->errorString();
    connecting_ = false;

    QString errorMsg;
    switch (error) {
    case QAbstractSocket::ConnectionRefusedError:
        errorMsg = "Connection refused";
        break;
    case QAbstractSocket::HostNotFoundError:
        errorMsg = "Host not found";
        break;
    case QAbstractSocket::SocketTimeoutError:
        errorMsg = "Connection timed out";
        break;
    case QAbstractSocket::NetworkError:
        errorMsg = "Network error";
        break;
    default:
        errorMsg = socket_->errorString();
        break;
    }

    failPendingCommands(errorMsg, ErrorSeverity::Critical, tr("Connection Error"),
                        tr("Could not send stream commands to the device: %1").arg(errorMsg));
}
