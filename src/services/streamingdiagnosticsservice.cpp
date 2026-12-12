/**
 * @file streamingdiagnosticsservice.cpp
 * @brief Implementation of the streaming diagnostics service.
 */

#include "streamingdiagnosticsservice.h"

#include "audiostreamreceiverservice.h"
#include "videostreamreceiverservice.h"

#include "utils/logging.h"

#include <QColor>
#include <QMutexLocker>
#include <QTimer>

#include <algorithm>

namespace {

/// Below this number of packets a stream has no rating.
constexpr quint64 MinRatedPackets = 100;

/// Counts every interruption of the sound and every freeze of the picture.
quint64 totalInterruptions(const DiagnosticsSnapshot &snapshot)
{
    return snapshot.audioPlayout.underruns + snapshot.audioPlayout.trims +
           snapshot.videoPlayout.stutters;
}

}  // namespace

StreamingDiagnosticsService::StreamingDiagnosticsService(QObject *parent)
    : QObject(parent), updateTimer_(new QTimer(this))
{
    updateTimer_->setInterval(DefaultUpdateIntervalMs);
    connect(updateTimer_, &QTimer::timeout, this, &StreamingDiagnosticsService::onUpdateTimer);
}

StreamingDiagnosticsService::~StreamingDiagnosticsService() = default;

void StreamingDiagnosticsService::setEnabled(bool enabled)
{
    if (enabled_ == enabled) {
        return;
    }

    enabled_ = enabled;

    if (enabled) {
        reset();
        uptimeTimer_.start();
        updateTimer_->start();
    } else {
        updateTimer_->stop();
    }
}

void StreamingDiagnosticsService::attachVideoReceiver(VideoStreamReceiverService *receiver)
{
    if (videoReceiver_) {
        disconnect(videoReceiver_, nullptr, this, nullptr);
    }

    videoReceiver_ = receiver;

    if (videoReceiver_) {
        connect(videoReceiver_, &VideoStreamReceiverService::statsUpdated, this,
                &StreamingDiagnosticsService::onVideoStatsUpdated);
    }
}

void StreamingDiagnosticsService::attachAudioReceiver(AudioStreamReceiverService *receiver)
{
    if (audioReceiver_) {
        disconnect(audioReceiver_, nullptr, this, nullptr);
    }

    audioReceiver_ = receiver;

    if (audioReceiver_) {
        connect(audioReceiver_, &AudioStreamReceiverService::statsUpdated, this,
                &StreamingDiagnosticsService::onAudioStatsUpdated);
    }
}

void StreamingDiagnosticsService::setUpdateInterval(int intervalMs)
{
    updateTimer_->setInterval(intervalMs);
}

DiagnosticsSnapshot StreamingDiagnosticsService::currentSnapshot() const
{
    DiagnosticsSnapshot snapshot;

    // Timing
    snapshot.uptimeMs = uptimeTimer_.isValid() ? uptimeTimer_.elapsed() : 0;

    // Video metrics
    snapshot.videoPacketsReceived = videoPacketsReceived_;
    snapshot.videoPacketsLost = videoPacketsLost_;
    snapshot.videoFramesCompleted = videoFramesCompleted_;
    snapshot.videoFramesIncomplete = videoFramesIncomplete_;
    snapshot.videoOutOfOrderPackets = videoOutOfOrderPackets_;

    if (videoPacketsReceived_ + videoPacketsLost_ > 0) {
        snapshot.videoPacketLossPercent =
            100.0 * static_cast<double>(videoPacketsLost_) /
            static_cast<double>(videoPacketsReceived_ + videoPacketsLost_);
    }

    if (videoFramesCompleted_ + videoFramesIncomplete_ > 0) {
        snapshot.videoFrameCompletionPercent =
            100.0 * static_cast<double>(videoFramesCompleted_) /
            static_cast<double>(videoFramesCompleted_ + videoFramesIncomplete_);
    }

    // Convert microseconds to milliseconds for jitter
    snapshot.videoPacketJitterMs = videoPacketIntervalStats_.stddev() / 1000.0;
    snapshot.videoFrameAssemblyTimeMs = videoFrameAssemblyStats_.mean() / 1000.0;

    // Video playback metrics
    if (videoPlayoutSource_) {
        snapshot.videoPlayout = videoPlayoutSource_();
    }

    // Audio metrics
    snapshot.audioPacketsReceived = audioPacketsReceived_;
    snapshot.audioPacketsLost = audioPacketsLost_;
    snapshot.audioSampleDiscontinuities = audioSampleDiscontinuities_;

    if (audioPacketsReceived_ + audioPacketsLost_ > 0) {
        snapshot.audioPacketLossPercent =
            100.0 * static_cast<double>(audioPacketsLost_) /
            static_cast<double>(audioPacketsReceived_ + audioPacketsLost_);
    }

    snapshot.audioPacketJitterMs = audioPacketIntervalStats_.stddev() / 1000.0;

    // Audio playback metrics
    if (audioPlayoutSource_) {
        snapshot.audioPlayout = audioPlayoutSource_();
    }

    // Overall quality, once there is enough to tell
    if (videoPacketsReceived_ >= MinRatedPackets || audioPacketsReceived_ >= MinRatedPackets) {
        snapshot.overallQuality =
            rateQuality(std::max(snapshot.videoPacketLossPercent, snapshot.audioPacketLossPercent),
                        snapshot.videoFrameCompletionPercent, recentInterruptions(snapshot));
    }

    return snapshot;
}

void StreamingDiagnosticsService::reset()
{
    videoPacketsReceived_ = 0;
    videoPacketsLost_ = 0;
    videoFramesCompleted_ = 0;
    videoFramesIncomplete_ = 0;
    videoOutOfOrderPackets_ = 0;
    lastVideoPacketTimeUs_ = 0;
    videoPacketIntervalStats_.clear();
    videoFrameAssemblyStats_.clear();
    currentFrameNumber_ = 0;
    currentFrameStartUs_ = 0;

    audioPacketsReceived_ = 0;
    audioPacketsLost_ = 0;
    audioSampleDiscontinuities_ = 0;
    lastAudioPacketTimeUs_ = 0;
    audioPacketIntervalStats_.clear();
    interruptionHistory_.clear();

    uptimeTimer_.restart();
}

VideoDiagnosticsCallback StreamingDiagnosticsService::videoCallback()
{
    VideoDiagnosticsCallback callback;

    callback.onPacketReceived = [this](qint64 arrivalTimeUs) { handleVideoPacket(arrivalTimeUs); };

    callback.onFrameStarted = [this](quint16 frameNumber, qint64 startTimeUs) {
        handleVideoFrameStart(frameNumber, startTimeUs);
    };

    callback.onFrameCompleted = [this](quint16 frameNumber, qint64 endTimeUs, bool complete) {
        handleVideoFrameComplete(frameNumber, endTimeUs, complete);
    };

    callback.onOutOfOrderPacket = [this]() { handleVideoOutOfOrder(); };

    return callback;
}

AudioDiagnosticsCallback StreamingDiagnosticsService::audioCallback()
{
    AudioDiagnosticsCallback callback;

    callback.onPacketReceived = [this](qint64 arrivalTimeUs) { handleAudioPacket(arrivalTimeUs); };

    callback.onSampleDiscontinuity = [this](int gap) { handleAudioDiscontinuity(gap); };

    return callback;
}

QString StreamingDiagnosticsService::qualityLevelString(QualityLevel level)
{
    switch (level) {
    case QualityLevel::Excellent:
        return tr("Excellent");
    case QualityLevel::Good:
        return tr("Good");
    case QualityLevel::Fair:
        return tr("Fair");
    case QualityLevel::Poor:
        return tr("Poor");
    case QualityLevel::Unknown:
    default:
        return tr("Unknown");
    }
}

QColor StreamingDiagnosticsService::qualityLevelColor(QualityLevel level)
{
    switch (level) {
    case QualityLevel::Excellent:
        return {0, 200, 0};  // Green
    case QualityLevel::Good:
        return {150, 200, 0};  // Yellow-Green
    case QualityLevel::Fair:
        return {255, 165, 0};  // Orange
    case QualityLevel::Poor:
        return {200, 0, 0};  // Red
    case QualityLevel::Unknown:
    default:
        return {128, 128, 128};  // Grey
    }
}

void StreamingDiagnosticsService::onUpdateTimer()
{
    if (!enabled_) {
        return;
    }

    const DiagnosticsSnapshot snapshot = currentSnapshot();
    interruptionHistory_.push_back(totalInterruptions(snapshot));
    if (interruptionHistory_.size() > RatedUpdates) {
        interruptionHistory_.pop_front();
    }
    emit diagnosticsUpdated(snapshot);
}

void StreamingDiagnosticsService::onVideoStatsUpdated(quint64 packetsReceived,
                                                      quint64 framesCompleted, quint64 packetsLost)
{
    if (!enabled_) {
        return;
    }

    videoPacketsReceived_ = packetsReceived;
    videoFramesCompleted_ = framesCompleted;
    videoPacketsLost_ = packetsLost;
}

void StreamingDiagnosticsService::onAudioStatsUpdated(quint64 packetsReceived, quint64 packetsLost)
{
    if (!enabled_) {
        return;
    }

    audioPacketsReceived_ = packetsReceived;
    audioPacketsLost_ = packetsLost;
}

quint64 StreamingDiagnosticsService::recentInterruptions(const DiagnosticsSnapshot &snapshot) const
{
    const quint64 before = interruptionHistory_.empty() ? 0 : interruptionHistory_.front();
    const quint64 now = totalInterruptions(snapshot);
    return now > before ? now - before : 0;
}

QualityLevel StreamingDiagnosticsService::rateQuality(double lossPercent, double completionPercent,
                                                      quint64 interruptions)
{
    if (lossPercent < 0.1 && completionPercent > 99.9 && interruptions == 0) {
        return QualityLevel::Excellent;
    }
    if (lossPercent < 1.0 && completionPercent > 99.0 && interruptions <= 1) {
        return QualityLevel::Good;
    }
    if (lossPercent < 5.0 && completionPercent > 95.0 && interruptions <= 5) {
        return QualityLevel::Fair;
    }
    return QualityLevel::Poor;
}

void StreamingDiagnosticsService::handleVideoPacket(qint64 arrivalTimeUs)
{
    if (!enabled_) {
        return;
    }

    if (lastVideoPacketTimeUs_ > 0) {
        qint64 interval = arrivalTimeUs - lastVideoPacketTimeUs_;
        videoPacketIntervalStats_.addSample(static_cast<double>(interval));
    }
    lastVideoPacketTimeUs_ = arrivalTimeUs;
}

void StreamingDiagnosticsService::handleVideoFrameStart(quint16 frameNumber, qint64 startTimeUs)
{
    if (!enabled_) {
        return;
    }

    currentFrameNumber_ = frameNumber;
    currentFrameStartUs_ = startTimeUs;
}

void StreamingDiagnosticsService::handleVideoFrameComplete(quint16 frameNumber, qint64 endTimeUs,
                                                           bool complete)
{
    if (!enabled_) {
        return;
    }

    if (frameNumber == currentFrameNumber_ && currentFrameStartUs_ > 0) {
        qint64 assemblyTime = endTimeUs - currentFrameStartUs_;
        videoFrameAssemblyStats_.addSample(static_cast<double>(assemblyTime));
    }

    if (complete) {
        videoFramesCompleted_++;
    } else {
        videoFramesIncomplete_++;
    }

    currentFrameStartUs_ = 0;
}

void StreamingDiagnosticsService::handleVideoOutOfOrder()
{
    if (enabled_) {
        videoOutOfOrderPackets_++;
    }
}

void StreamingDiagnosticsService::handleAudioPacket(qint64 arrivalTimeUs)
{
    if (!enabled_) {
        return;
    }

    if (lastAudioPacketTimeUs_ > 0) {
        qint64 interval = arrivalTimeUs - lastAudioPacketTimeUs_;
        audioPacketIntervalStats_.addSample(static_cast<double>(interval));
    }
    lastAudioPacketTimeUs_ = arrivalTimeUs;
}

void StreamingDiagnosticsService::handleAudioDiscontinuity(int gap)
{
    Q_UNUSED(gap)
    if (enabled_) {
        audioSampleDiscontinuities_++;
    }
}

void StreamingDiagnosticsService::setAudioPlayoutSource(
    std::function<audiostream::PlayoutBuffer::Stats()> source)
{
    audioPlayoutSource_ = std::move(source);
}

void StreamingDiagnosticsService::setVideoPlayoutSource(
    std::function<videostream::FramePlayout::Stats()> source)
{
    videoPlayoutSource_ = std::move(source);
}
