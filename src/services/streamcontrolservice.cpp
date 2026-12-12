/**
 * @file streamcontrolservice.cpp
 * @brief Implementation of stream control through the device's REST API.
 */

#include "streamcontrolservice.h"

#include "irestclient.h"

#include "utils/logging.h"

#include <utility>

StreamControlService::StreamControlService(IRestClient *restClient, QObject *parent)
    : IStreamControlService(parent), restClient_(restClient)
{
    Q_ASSERT(restClient_ && "IRestClient is required");

    connect(restClient, &IRestClient::streamStarted, this, &StreamControlService::onStreamStarted);
    connect(restClient, &IRestClient::streamStartFailed, this,
            &StreamControlService::onStreamStartFailed);
    connect(restClient, &IRestClient::streamStopped, this,
            &StreamControlService::onStreamStopSettled);
    connect(restClient, &IRestClient::streamStopFailed, this,
            [this](DeviceStream /*stream*/, const QString &error) {
                // The user asked for quiet and got it: nothing is received any more
                qCWarning(LogStreaming) << "The device did not confirm a stream stop:" << error;
                onStreamStopSettled();
            });
}

void StreamControlService::startAllStreams(const QString &targetHost, quint16 videoPort,
                                           quint16 audioPort)
{
    const Targets targets{QStringLiteral("%1:%2").arg(targetHost).arg(videoPort),
                          QStringLiteral("%1:%2").arg(targetHost).arg(audioPort)};
    if (isIdle()) {
        sendStart(targets);
        return;
    }
    stopAllStreams();
    nextTargets_ = targets;
}

void StreamControlService::stopAllStreams()
{
    nextTargets_.reset();
    switch (phase_) {
    case Phase::Idle:
        sendStops();
        break;
    case Phase::StartingVideo:
    case Phase::StartingAudio:
        startAbandoned_ = true;
        break;
    case Phase::Stopping:
        break;
    }
}

void StreamControlService::sendStart(const Targets &targets)
{
    if (!restClient_) {
        return;
    }
    targets_ = targets;
    startAbandoned_ = false;
    phase_ = Phase::StartingVideo;
    restClient_->startStream(DeviceStream::Video, targets_.video);
}

void StreamControlService::sendStops()
{
    if (!restClient_) {
        return;
    }
    phase_ = Phase::Stopping;
    unansweredStops_ = 2;
    restClient_->stopStream(DeviceStream::Video);
    restClient_->stopStream(DeviceStream::Audio);
}

bool StreamControlService::isStarting(DeviceStream stream) const
{
    return phase_ == (stream == DeviceStream::Video ? Phase::StartingVideo : Phase::StartingAudio);
}

void StreamControlService::onStreamStarted(DeviceStream stream)
{
    if (!isStarting(stream)) {
        return;
    }
    if (startAbandoned_) {
        sendStops();
        return;
    }
    if (stream == DeviceStream::Video) {
        phase_ = Phase::StartingAudio;
        restClient_->startStream(DeviceStream::Audio, targets_.audio);
        return;
    }
    phase_ = Phase::Idle;
    emit started();
    becomeIdle();
}

void StreamControlService::onStreamStartFailed(DeviceStream stream, const QString &error)
{
    if (!isStarting(stream)) {
        return;
    }
    if (startAbandoned_) {
        // Stop all the same: a start that timed out here may still succeed on the device
        sendStops();
        return;
    }
    phase_ = Phase::Idle;
    emit startFailed(error);
    becomeIdle();
}

void StreamControlService::onStreamStopSettled()
{
    if (phase_ != Phase::Stopping || --unansweredStops_ > 0) {
        return;
    }
    phase_ = Phase::Idle;
    if (nextTargets_) {
        sendStart(*std::exchange(nextTargets_, std::nullopt));
        return;
    }
    becomeIdle();
}

void StreamControlService::becomeIdle()
{
    // A receiver of started() or startFailed() may have asked for something new
    if (isIdle()) {
        emit idle();
    }
}
