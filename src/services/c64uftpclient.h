#ifndef C64UFTPCLIENT_H
#define C64UFTPCLIENT_H

#include "ftpresponsehandler.h"
#include "iftpclient.h"

#include "ftp/ftpcommandqueue.h"
#include "ftp/ftptransferstate.h"

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QTcpSocket>
#include <QTimer>

#include <memory>
#include <optional>

/**
 * @brief Asynchronous FTP client for Ultimate 64/II+ devices.
 *
 * Coordinates FtpResponseHandler (protocol logic), FtpCommandQueue, and
 * FtpTransferState. Owns the TCP sockets and delegates response
 * interpretation to the handler via FtpResponseContext / FtpResponseAction.
 *
 * @par Example usage:
 * @code
 * C64UFtpClient *ftp = new C64UFtpClient(this);
 * ftp->setHost("192.168.1.64");
 * ftp->setCredentials("admin", "password");
 *
 * connect(ftp, &C64UFtpClient::connected, this, &MyClass::onConnected);
 * connect(ftp, &C64UFtpClient::directoryListed, this, &MyClass::onListing);
 *
 * ftp->connectToHost();
 * @endcode
 */
class C64UFtpClient : public IFtpClient
{
    Q_OBJECT

public:
    /// @name FTP Protocol Constants
    /// @{
    static constexpr quint16 DefaultPort = 21;         ///< Default FTP control port
    static constexpr int ConnectionTimeoutMs = 15000;  ///< Connection timeout in milliseconds
    /// Longest wait for the replies to ABOR before dispatching the next command.
    /// Servers differ in how many replies they send, so this bounds the wait.
    static constexpr int AbortReplyTimeoutMs = 2000;
    static constexpr qint64 UploadChunkSize =
        qint64{64} * 1024;                             ///< Bytes read from disk per upload write
    static constexpr int FtpReplyCodeLength = 3;       ///< Length of FTP reply code
    static constexpr int FtpReplyTextOffset = 4;       ///< Offset to reply text after code
    static constexpr int CrLfLength = 2;               ///< Length of CRLF line ending
    static constexpr int PassivePortMultiplier = 256;  ///< Multiplier for passive port calculation
    /// @}

    /// @name FTP Response Codes (RFC 959)
    /// @{
    static constexpr int FtpReplyFinalThreshold = 200;    ///< Codes >= this complete a command
    static constexpr int FtpReplyServiceReady = 220;      ///< Service ready for new user
    static constexpr int FtpReplyUserLoggedIn = 230;      ///< User logged in, proceed
    static constexpr int FtpReplyPasswordRequired = 331;  ///< User name okay, need password
    static constexpr int FtpReplyPathCreated = 257;       ///< Pathname created
    static constexpr int FtpReplyActionOk = 250;          ///< Requested file action okay
    static constexpr int FtpReplyEnteringPassive = 227;   ///< Entering passive mode
    static constexpr int FtpReplyFileStatusOk = 150;      ///< File status okay, opening connection
    static constexpr int FtpReplyDataConnectionOpen = 125;  ///< Data connection already open
    static constexpr int FtpReplyTransferComplete = 226;    ///< Transfer complete
    static constexpr int FtpReplyPendingFurtherInfo =
        350;                                            ///< Requested action pending further info
    static constexpr int FtpReplyErrorThreshold = 400;  ///< Codes >= this indicate error
    static constexpr int FtpReplyFileExists = 553;      ///< File/directory already exists
    /// @}

    /**
     * @brief Constructs an FTP client.
     * @param parent Optional parent QObject for memory management.
     */
    explicit C64UFtpClient(QObject *parent = nullptr);

    /**
     * @brief Destructor. Disconnects if connected.
     */
    ~C64UFtpClient() override;

    /**
     * @brief Sets the target host and port.
     * @param host Hostname or IP address of the FTP server.
     * @param port FTP control port (default: 21).
     */
    void setHost(const QString &host, quint16 port = DefaultPort) override;

    /**
     * @brief Returns the currently configured host.
     * @return The hostname or IP address.
     */
    [[nodiscard]] QString host() const override { return host_; }

    /**
     * @brief Sets login credentials.
     * @param user Username for FTP login.
     * @param password Password for FTP login.
     */
    void setCredentials(const QString &user, const QString &password) override;

    /**
     * @brief Returns the current connection state.
     * @return The current State enum value.
     */
    [[nodiscard]] State state() const override { return state_; }

    /**
     * @brief Checks if the client is connected and ready.
     * @return True if in Ready or Busy state.
     */
    [[nodiscard]] bool isConnected() const override
    {
        return state_ == State::Ready || state_ == State::Busy;
    }

    /**
     * @brief Checks if successfully logged in.
     * @return True if authentication completed successfully.
     */
    [[nodiscard]] bool isLoggedIn() const override { return loggedIn_; }

    /// @name Connection Management
    /// @{

    /**
     * @brief Initiates connection to the configured host.
     */
    void connectToHost() override;

    /**
     * @brief Disconnects from the FTP server.
     */
    void disconnect() override;
    /// @}

    /// @name Directory Operations
    /// @{
    void list(const QString &path = QString()) override;
    void changeDirectory(const QString &path) override;
    void makeDirectory(const QString &path) override;
    void removeDirectory(const QString &path) override;
    [[nodiscard]] QString currentDirectory() const override { return currentDir_; }
    /// @}

    /// @name File Operations
    /// @{
    void download(const QString &remotePath, const QString &localPath) override;
    void downloadToMemory(const QString &remotePath) override;
    void upload(const QString &localPath, const QString &remotePath) override;
    void remove(const QString &path) override;
    void rename(const QString &oldPath, const QString &newPath) override;
    /// @}

    /**
     * @brief Aborts the in-flight data transfer (LIST, RETR or STOR).
     *
     * Sends ABOR and consumes the server's replies to it (and to the aborted
     * transfer command) before the next queued command is dispatched, so
     * replies are never paired with the wrong command. If a transfer prelude
     * (TYPE/PASV) is in flight, its reply is consumed and the transfer is not
     * started. Only the in-flight operation is cancelled: commands queued by
     * other callers stay queued and run afterwards. No signal is emitted for
     * the cancelled operation. A no-op when not logged in, when idle, or when
     * the in-flight command is control-only (CWD, MKD, DELE, ...).
     */
    void abort() override;
    void abortIfInFlight(Operation operation, const QString &remotePath) override;

private slots:
    void onControlConnected();
    void onControlDisconnected();
    void onControlReadyRead();
    void onControlError(QAbstractSocket::SocketError error);
    void onConnectionTimeout();

    void onDataConnected();
    void onDataReadyRead();
    void onDataDisconnected();
    void onDataError(QAbstractSocket::SocketError error);
    void onDataBytesWritten(qint64 bytes);

    void onAbortReplyTimeout();

private:
    using Command = FtpCommandQueue::Command;
    using PendingCommand = FtpCommandQueue::PendingCommand;

    void setState(State state);
    void sendCommand(const QString &command);
    void queueCommand(Command cmd, const QString &arg = QString(),
                      const QString &localPath = QString(), quint64 operationId = 0);
    void queueRetrCommand(const QString &remotePath, const QString &localPath,
                          std::shared_ptr<QFile> file, bool isMemory, quint64 operationId);
    void queueStorCommand(const QString &remotePath, const QString &localPath,
                          std::shared_ptr<QFile> file, quint64 operationId);
    /// The public request an operation id stands for (see IFtpClient::operationFailed).
    struct Request
    {
        Operation operation = Operation::List;
        QString remotePath;
        QString localPath;
    };

    /// Allocates the id that groups the commands of one public operation.
    [[nodiscard]] quint64 beginOperation(const Request &request);
    /// Emits operationFailed() if @p operationId stands for a public request,
    /// otherwise error() (a failure of the connection itself, e.g. login).
    void reportOperationError(quint64 operationId, const QString &message);
    /// Emits operationFailed() for @p request; its requester reports it to the user.
    void reportRequestError(const Request &request, const QString &message);
    /// Drops the not-yet-sent commands of the operation currently in flight.
    void dropRestOfCurrentOperation();
    void processNextCommand();
    void drainCommandQueue();
    void resetTransferState();
    void performDisconnectCleanup();
    void resetCommandTracking();
    void abandonControlConnection();
    void abortDataConnection();
    /// Opens the ".part" file a download is written to; nullptr if it cannot be created.
    [[nodiscard]] static std::shared_ptr<QFile> openPartialDownload(const QString &localPath);
    /// Ends the current download operation when its local file cannot be created.
    void failDownloadBeforeStart();
    /// Moves a completed ".part" file over @p localPath; returns an error message on failure.
    [[nodiscard]] static QString commitPartialDownload(const QString &localPath);
    /// Closes and deletes the ".part" file of an unfinished download, if any.
    void discardPartialDownloads();
    void discardDataTransfer();
    void discardReply(int code);
    [[nodiscard]] bool ensureLoggedIn(const QString &operation, const Request &request);

    /// Builds a context snapshot for the response handler.
    [[nodiscard]] FtpResponseContext buildContext() const;

    /// Applies an action returned by the response handler.
    void applyAction(const FtpResponseAction &action);

    void applyTransferStateMutations(const FtpResponseAction &action);
    void applyConnectionStateChanges(const FtpResponseAction &action);
    void emitResponseSignals(const FtpResponseAction &action, quint64 operationId);
    void executeResponseAction(const FtpResponseAction &action);
    void startUpload();
    void sendNextUploadChunks();
    /// Reports @p message once and ends the in-flight LIST/RETR/STOR operation.
    void failInFlightTransfer(const QString &message);
    void connectDataSocketForAction(const FtpResponseAction &action);

    // Network connections
    QTcpSocket *controlSocket_ = nullptr;
    QTcpSocket *dataSocket_ = nullptr;
    QTimer *connectionTimer_ = nullptr;
    QTimer *abortReplyTimer_ = nullptr;

    // Configuration
    QString host_;
    quint16 port_ = 21;
    QString user_ = "anonymous";
    QString password_;

    // Connection state
    State state_ = State::Disconnected;
    bool loggedIn_ = false;
    QString currentDir_ = "/";

    // Command processing
    Command currentCommand_ = Command::None;
    QString currentArg_;
    QString currentLocalPath_;
    quint64 currentOperationId_ = 0;
    quint64 nextOperationId_ = 1;  ///< 0 is reserved for internal (login) commands
    /// Requests of queued or in-flight operations, keyed by operation id
    QHash<quint64, Request> requests_;
    FtpCommandQueue commandQueue_;
    QString responseBuffer_;
    bool awaitingFinalReply_ = false;  ///< Current command has not had its 2xx-5xx reply yet
    int repliesToDiscard_ = 0;         ///< Final replies still to swallow (abort) before resuming

    // Data transfer state
    FtpTransferState transferState_;

    /// Progress of the STOR currently streaming its file to the data connection.
    struct UploadProgress
    {
        bool active = false;         ///< Server accepted STOR; file is being sent
        bool allDataQueued = false;  ///< Whole file handed to the socket; close pending
        qint64 bytesSent = 0;        ///< Bytes written to the network so far
    };
    UploadProgress upload_;

    // Response interpretation (owned, Qt parent)
    FtpResponseHandler *responseHandler_ = nullptr;
};

#endif  // C64UFTPCLIENT_H
