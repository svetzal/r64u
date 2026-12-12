#ifndef ISTREAMCONTROLSERVICE_H
#define ISTREAMCONTROLSERVICE_H

#include <QObject>
#include <QString>

/**
 * @brief Abstract interface for starting and stopping the device's video and audio streams.
 *
 * The two streams are one session: they start together or not at all. Requests are
 * answered asynchronously, and answers only ever concern the latest session: once
 * stopAllStreams() has been called, nothing more is heard of the start before it.
 *
 * Concrete implementations include StreamControlService (production) and
 * MockStreamControlService (test).
 */
class IStreamControlService : public QObject
{
    Q_OBJECT

public:
    explicit IStreamControlService(QObject *parent = nullptr) : QObject(parent) {}
    ~IStreamControlService() override = default;

    /**
     * @brief Asks the device to stream video and audio, replacing any earlier session.
     *
     * Answered by either started() or startFailed(), unless stopped first.
     * @param targetHost IP address to receive the streams.
     * @param videoPort UDP port for video.
     * @param audioPort UDP port for audio.
     */
    virtual void startAllStreams(const QString &targetHost, quint16 videoPort,
                                 quint16 audioPort) = 0;

    /**
     * @brief Asks the device to stop both streams.
     *
     * A start still in progress is followed by a stop, so the device ends up stopped.
     */
    virtual void stopAllStreams() = 0;

    /**
     * @brief Returns whether the device has answered everything asked of it so far.
     */
    [[nodiscard]] virtual bool isIdle() const = 0;

signals:
    /**
     * @brief Emitted when the device has accepted both streams.
     */
    void started();

    /**
     * @brief Emitted once when the device did not start one of the streams.
     *
     * The other stream may be running: call stopAllStreams(). This is not a report
     * to the user; StreamingService turns it into one.
     * @param deviceError Why, in the words of the device or the network layer.
     */
    void startFailed(const QString &deviceError);

    /**
     * @brief Emitted when isIdle() becomes true.
     */
    void idle();
};

#endif  // ISTREAMCONTROLSERVICE_H
