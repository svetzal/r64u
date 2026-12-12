#ifndef STREAMCONTROLSERVICE_H
#define STREAMCONTROLSERVICE_H

#include "devicetypes.h"
#include "istreamcontrolservice.h"

#include <QPointer>

#include <optional>

class IRestClient;

/**
 * @brief Controls the device's streams through its REST API.
 *
 * The device handles requests that overlap in any order, and a start can take it a
 * second or more. So a start is never overtaken: video is started before audio, a
 * stop waits for the answer to a start in progress, and a new start waits for the
 * answers to the stops before it. That also makes every answer attributable to
 * the one request it belongs to.
 */
class StreamControlService : public IStreamControlService
{
    Q_OBJECT

public:
    /**
     * @brief Constructs a stream control service.
     * @param restClient Shared REST client; not owned.
     * @param parent Optional parent QObject for memory management.
     */
    explicit StreamControlService(IRestClient *restClient, QObject *parent = nullptr);

    void startAllStreams(const QString &targetHost, quint16 videoPort, quint16 audioPort) override;
    void stopAllStreams() override;
    [[nodiscard]] bool isIdle() const override { return phase_ == Phase::Idle; }

private:
    /// What the device has been asked and not yet answered.
    enum class Phase { Idle, StartingVideo, StartingAudio, Stopping };

    /// Where a session's streams go, as "IP:port".
    struct Targets
    {
        QString video;
        QString audio;
    };

    void onStreamStarted(DeviceStream stream);
    void onStreamStartFailed(DeviceStream stream, const QString &error);
    void onStreamStopSettled();

    void sendStart(const Targets &targets);
    void sendStops();
    void becomeIdle();

    /// Whether the answer is to the start in progress.
    [[nodiscard]] bool isStarting(DeviceStream stream) const;

    QPointer<IRestClient> restClient_;

    Phase phase_ = Phase::Idle;
    Targets targets_;                     ///< Of the start in progress
    bool startAbandoned_ = false;         ///< Stop as soon as the start in progress is answered
    int unansweredStops_ = 0;             ///< While Stopping
    std::optional<Targets> nextTargets_;  ///< Start these once stopped
};

#endif  // STREAMCONTROLSERVICE_H
