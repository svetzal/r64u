#ifndef STREAMCONTROLSERVICE_H
#define STREAMCONTROLSERVICE_H

#include "istreamcontrolservice.h"

#include "core/streamprotocolcore.h"

#include <QHostAddress>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

#include <chrono>

/**
 * @brief TCP client for controlling C64 Ultimate video/audio streams.
 *
 * This class manages the TCP connection to port 64 on the C64 Ultimate device
 * and sends commands to start/stop video and audio streaming. The protocol uses
 * binary commands with the following format:
 *
 * Start stream: [cmd] 0xFF [len_lo] [len_hi] [duration_lo] [duration_hi] [IP:PORT]
 * Stop stream:  [cmd] 0xFF 0x00 0x00
 *
 * Where cmd is:
 * - 0x20: Start video stream
 * - 0x21: Start audio stream
 * - 0x30: Stop video stream
 * - 0x31: Stop audio stream
 *
 * When a network password is set, each connection first presents it and waits for
 * the device's answer; commands sent earlier would make the device hang up, and
 * closing with its answer unread could reset the connection and lose them.
 *
 * @par Example usage:
 * @code
 * StreamControlService *client = new StreamControlService(this);
 * client->setHost("192.168.1.64");
 *
 * connect(client, &StreamControlService::commandSucceeded, this, &MyClass::onSuccess);
 * connect(client, &StreamControlService::commandFailed, this, &MyClass::onError);
 *
 * client->startVideoStream("192.168.1.100", 21000);
 * @endcode
 */
class StreamControlService : public IStreamControlService
{
    Q_OBJECT

public:
    /// TCP port used for stream control on C64 Ultimate devices
    static constexpr quint16 ControlPort = 64;

    /// Default video stream port
    static constexpr quint16 DefaultVideoPort = 21000;

    /// Default audio stream port
    static constexpr quint16 DefaultAudioPort = 21001;

    /// How long the device may take to answer the password. A rejection takes it about a second.
    static constexpr std::chrono::milliseconds DefaultAuthenticationTimeout{3000};

    /**
     * @brief Constructs a stream control client.
     * @param parent Optional parent QObject for memory management.
     */
    explicit StreamControlService(QObject *parent = nullptr);

    /**
     * @brief Destructor. Closes any open connection.
     */
    ~StreamControlService() override;

    /**
     * @brief Sets the target C64 Ultimate host.
     * @param host Hostname or IP address of the device.
     */
    void setHost(const QString &host) override;

    /**
     * @brief Returns the currently configured host.
     * @return The hostname or IP address.
     */
    [[nodiscard]] QString host() const override { return host_; }

    /**
     * @brief Overrides the TCP port commands are sent to (default: ControlPort).
     * @param port Port the device listens on for stream control.
     */
    void setControlPort(quint16 port) { controlPort_ = port; }

    /**
     * @brief Sets the network password, used from the next connection on.
     * @param password The password; when empty, commands are sent without authenticating.
     */
    void setPassword(const QString &password) override { password_ = password; }

    /**
     * @brief Overrides how long to wait for the answer to the password.
     * @param timeout Longest wait (default: DefaultAuthenticationTimeout).
     */
    void setAuthenticationTimeout(std::chrono::milliseconds timeout)
    {
        authReplyTimer_->setInterval(timeout);
    }

    /// @name Stream Control
    /// @{

    /**
     * @brief Starts the video stream to the specified target.
     * @param targetHost IP address to receive the video stream.
     * @param targetPort UDP port to receive the video stream (default: 21000).
     * @param durationTicks Stream duration in 5ms ticks (0 = infinite).
     */
    void startVideoStream(const QString &targetHost, quint16 targetPort = DefaultVideoPort,
                          quint16 durationTicks = 0);

    /**
     * @brief Starts the audio stream to the specified target.
     * @param targetHost IP address to receive the audio stream.
     * @param targetPort UDP port to receive the audio stream (default: 21001).
     * @param durationTicks Stream duration in 5ms ticks (0 = infinite).
     */
    void startAudioStream(const QString &targetHost, quint16 targetPort = DefaultAudioPort,
                          quint16 durationTicks = 0);

    /**
     * @brief Stops the video stream.
     */
    void stopVideoStream();

    /**
     * @brief Stops the audio stream.
     */
    void stopAudioStream();

    /**
     * @brief Starts both video and audio streams to the specified target.
     * @param targetHost IP address to receive the streams.
     * @param videoPort UDP port for video (default: 21000).
     * @param audioPort UDP port for audio (default: 21001).
     */
    void startAllStreams(const QString &targetHost, quint16 videoPort = DefaultVideoPort,
                         quint16 audioPort = DefaultAudioPort) override;

    /**
     * @brief Stops both video and audio streams.
     */
    void stopAllStreams() override;

    /**
     * @brief Clears any pending commands without sending them.
     */
    void clearPendingCommands() override;

    /**
     * @brief Returns true when no command is queued and the control connection is closed.
     */
    [[nodiscard]] bool isIdle() const override;
    /// @}

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);
    void onSocketReadyRead();
    void onAuthenticationTimeout();

private:
    /// Convenience alias for protocol command types.
    using CommandType = streamprotocol::CommandType;

    /// Pending command structure
    struct PendingCommand
    {
        CommandType type;
        QString description;
        QByteArray data;
    };

    void sendCommand(const PendingCommand &command);
    void connectAndSend();
    void authenticate();
    void sendPendingAndClose();

    /// Gives up on this connection and everything queued for it, because of the password.
    void failAuthentication(const QString &reason);

    /// Fails every queued command, then reports once. Never reconnects for them.
    void failPendingCommands(const QString &reason, ErrorSeverity severity, const QString &title,
                             const QString &details);
    void emitIdleIfSettled();

    // Network
    QTcpSocket *socket_ = nullptr;

    /// Active exactly while the password has been sent and its answer is awaited.
    QTimer *authReplyTimer_ = nullptr;

    // Configuration
    QString host_;
    QString password_;  ///< Never log this
    quint16 controlPort_ = ControlPort;

    // Command queue
    QList<PendingCommand> pendingCommands_;
    bool connecting_ = false;
};

#endif  // STREAMCONTROLSERVICE_H
