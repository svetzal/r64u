#ifndef ISTREAMCONTROLSERVICE_H
#define ISTREAMCONTROLSERVICE_H

#include "ierroremitter.h"

#include <QString>

/**
 * @brief Abstract interface for controlling C64 Ultimate streaming sessions.
 *
 * Concrete implementations include StreamControlService (production) and
 * MockStreamControlService (test).
 */
class IStreamControlService : public IErrorEmitter
{
    Q_OBJECT

public:
    explicit IStreamControlService(QObject *parent = nullptr) : IErrorEmitter(parent) {}
    ~IStreamControlService() override = default;

    /**
     * @brief Sets the target C64 Ultimate host.
     * @param host Hostname or IP address of the device.
     */
    virtual void setHost(const QString &host) = 0;

    /**
     * @brief Returns the currently configured host.
     */
    [[nodiscard]] virtual QString host() const = 0;

    /**
     * @brief Sets the device's network password, presented before any command.
     * @param password The password; empty when the device has none.
     */
    virtual void setPassword(const QString &password) = 0;

    /**
     * @brief Starts both video and audio streams to the specified target.
     * @param targetHost IP address to receive the streams.
     * @param videoPort UDP port for video.
     * @param audioPort UDP port for audio.
     */
    virtual void startAllStreams(const QString &targetHost, quint16 videoPort,
                                 quint16 audioPort) = 0;

    /**
     * @brief Stops both video and audio streams.
     */
    virtual void stopAllStreams() = 0;

    /**
     * @brief Clears any pending commands without sending them.
     */
    virtual void clearPendingCommands() = 0;

    /**
     * @brief Returns whether every command issued so far has settled.
     *
     * A command settles once it has been delivered to the device or has failed.
     * @return true when nothing is queued or in flight.
     */
    [[nodiscard]] virtual bool isIdle() const = 0;

signals:
    /**
     * @brief Emitted when a command succeeds.
     * @param command Description of the command that succeeded.
     */
    void commandSucceeded(const QString &command);

    /**
     * @brief Emitted when a command fails.
     *
     * The implementation tells the user itself, through errorReported(), once for
     * everything that failed for the same reason; receivers must not report it again.
     * @param command Description of the command that failed.
     * @param error Error description.
     */
    void commandFailed(const QString &command, const QString &error);

    /**
     * @brief Emitted when the last outstanding command settles and isIdle() becomes true.
     */
    void idle();
};

#endif  // ISTREAMCONTROLSERVICE_H
