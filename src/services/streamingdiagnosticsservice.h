#ifndef STREAMINGDIAGNOSTICSSERVICE_H
#define STREAMINGDIAGNOSTICSSERVICE_H

#include "core/audioplayoutbuffer.h"
#include "core/videoframeplayout.h"
#include "utils/rollingstats.h"

#include <QElapsedTimer>
#include <QObject>

#include <deque>
#include <functional>

class VideoStreamReceiverService;
class AudioStreamReceiverService;
class QTimer;

/**
 * @brief Quality level classification for streaming.
 */
enum class QualityLevel {
    Unknown,    ///< Not enough data to determine quality
    Excellent,  ///< < 0.1% loss, > 99.9% completion, no recent interruptions
    Good,       ///< < 1% loss, > 99% completion, at most 1 recent interruption
    Fair,       ///< < 5% loss, > 95% completion, at most 5 recent interruptions
    Poor        ///< Anything worse
};

/**
 * @brief Snapshot of streaming diagnostics at a point in time.
 */
struct DiagnosticsSnapshot
{
    // Overall quality
    QualityLevel overallQuality = QualityLevel::Unknown;

    // Video network metrics
    quint64 videoPacketsReceived = 0;
    quint64 videoPacketsLost = 0;
    quint64 videoFramesCompleted = 0;
    quint64 videoFramesIncomplete = 0;
    double videoPacketLossPercent = 0.0;
    double videoFrameCompletionPercent = 100.0;
    double videoPacketJitterMs = 0.0;       ///< stddev of inter-packet times
    double videoFrameAssemblyTimeMs = 0.0;  ///< Average time to assemble a frame
    quint64 videoOutOfOrderPackets = 0;

    // Video playback metrics
    videostream::FramePlayout::Stats videoPlayout;  ///< Waiting frames and stutters

    // Audio network metrics
    quint64 audioPacketsReceived = 0;
    quint64 audioPacketsLost = 0;
    double audioPacketLossPercent = 0.0;
    double audioPacketJitterMs = 0.0;
    quint64 audioSampleDiscontinuities = 0;

    // Audio playback metrics
    audiostream::PlayoutBuffer::Stats audioPlayout;  ///< Reserve, underruns and trims

    // Timing
    qint64 uptimeMs = 0;  ///< Time since diagnostics started
};

/**
 * @brief Callback interface for high-frequency video timing data.
 */
struct VideoDiagnosticsCallback
{
    std::function<void(qint64 arrivalTimeUs)> onPacketReceived;
    std::function<void(quint16 frameNumber, qint64 startTimeUs)> onFrameStarted;
    std::function<void(quint16 frameNumber, qint64 endTimeUs, bool complete)> onFrameCompleted;
    std::function<void()> onOutOfOrderPacket;
};

/**
 * @brief Callback interface for high-frequency audio timing data.
 */
struct AudioDiagnosticsCallback
{
    std::function<void(qint64 arrivalTimeUs)> onPacketReceived;
    std::function<void(int gap)> onSampleDiscontinuity;
};

/**
 * @brief Real-time streaming quality diagnostics service.
 *
 * This service collects metrics from video and audio stream receivers,
 * calculates rolling statistics, and emits periodic updates with
 * quality assessments.
 *
 * @par Example usage:
 * @code
 * StreamingDiagnosticsService *diagnostics = new StreamingDiagnosticsService(this);
 * diagnostics->attachVideoReceiver(videoReceiver);
 * diagnostics->attachAudioReceiver(audioReceiver);
 *
 * connect(diagnostics, &StreamingDiagnosticsService::diagnosticsUpdated,
 *         this, &MyClass::onDiagnosticsUpdate);
 *
 * diagnostics->setEnabled(true);
 * @endcode
 */
class StreamingDiagnosticsService : public QObject
{
    Q_OBJECT

public:
    /// Default update interval in milliseconds
    static constexpr int DefaultUpdateIntervalMs = 500;

    /// Number of updates over which interruptions count as recent (30 s at the default interval)
    static constexpr size_t RatedUpdates = 60;

    /// Rolling window size for statistics
    static constexpr size_t StatisticsWindowSize = 100;

    /**
     * @brief Constructs a streaming diagnostics service.
     * @param parent Optional parent QObject for memory management.
     */
    explicit StreamingDiagnosticsService(QObject *parent = nullptr);

    /**
     * @brief Destructor.
     */
    ~StreamingDiagnosticsService() override;

    /**
     * @brief Enables or disables diagnostics collection.
     * @param enabled true to enable, false to disable.
     *
     * When disabled, no metrics are collected and no signals are emitted,
     * ensuring zero overhead when not in use.
     */
    void setEnabled(bool enabled);

    /**
     * @brief Returns whether diagnostics collection is enabled.
     * @return true if enabled, false otherwise.
     */
    [[nodiscard]] bool isEnabled() const { return enabled_; }

    /**
     * @brief Attaches a video stream receiver for monitoring.
     * @param receiver The video receiver to monitor.
     */
    void attachVideoReceiver(VideoStreamReceiverService *receiver);

    /**
     * @brief Attaches an audio stream receiver for monitoring.
     * @param receiver The audio receiver to monitor.
     */
    void attachAudioReceiver(AudioStreamReceiverService *receiver);

    /**
     * @brief Sets the update interval for diagnostics updates.
     * @param intervalMs Interval in milliseconds.
     */
    void setUpdateInterval(int intervalMs);

    /**
     * @brief Returns the current diagnostics snapshot.
     * @return Current diagnostics data.
     */
    [[nodiscard]] DiagnosticsSnapshot currentSnapshot() const;

    /**
     * @brief Resets all collected statistics.
     */
    void reset();

    /**
     * @brief Returns the video diagnostics callback for the receiver to use.
     * @return Callback structure with timing functions.
     */
    [[nodiscard]] VideoDiagnosticsCallback videoCallback();

    /**
     * @brief Returns the audio diagnostics callback for the receiver to use.
     * @return Callback structure with timing functions.
     */
    [[nodiscard]] AudioDiagnosticsCallback audioCallback();

    /**
     * @brief Sets where snapshots get the state of audio playback from.
     * @param source Called for each snapshot. Whatever it uses must outlive this service.
     */
    void setAudioPlayoutSource(std::function<audiostream::PlayoutBuffer::Stats()> source);

    /**
     * @brief Sets where snapshots get the state of the video display from.
     * @param source Called for each snapshot; empty for none. Remove it before anything
     *        that it uses is destroyed.
     */
    void setVideoPlayoutSource(std::function<videostream::FramePlayout::Stats()> source);

    /**
     * @brief Rates a stream by what the user sees and hears of it.
     *
     * Uneven arrivals do not count: playback either hides them or is interrupted.
     * @param lossPercent Packets lost, of the worst of video and audio.
     * @param completionPercent Video frames that arrived complete.
     * @param interruptions Recent interruptions of the sound and freezes of the picture.
     */
    [[nodiscard]] static QualityLevel rateQuality(double lossPercent, double completionPercent,
                                                  quint64 interruptions);

    /**
     * @brief Returns a string representation of a quality level.
     * @param level The quality level.
     * @return Human-readable quality string.
     */
    static QString qualityLevelString(QualityLevel level);

    /**
     * @brief Returns a color for a quality level.
     * @param level The quality level.
     * @return Color suitable for UI display.
     */
    static QColor qualityLevelColor(QualityLevel level);

signals:
    /**
     * @brief Emitted periodically with updated diagnostics.
     * @param snapshot Current diagnostics data.
     */
    void diagnosticsUpdated(const DiagnosticsSnapshot &snapshot);

private slots:
    void onUpdateTimer();
    void onVideoStatsUpdated(quint64 packetsReceived, quint64 framesCompleted, quint64 packetsLost);
    void onAudioStatsUpdated(quint64 packetsReceived, quint64 packetsLost);

private:
    [[nodiscard]] quint64 recentInterruptions(const DiagnosticsSnapshot &snapshot) const;

    // Callback handlers (called from receiver threads)
    void handleVideoPacket(qint64 arrivalTimeUs);
    void handleVideoFrameStart(quint16 frameNumber, qint64 startTimeUs);
    void handleVideoFrameComplete(quint16 frameNumber, qint64 endTimeUs, bool complete);
    void handleVideoOutOfOrder();
    void handleAudioPacket(qint64 arrivalTimeUs);
    void handleAudioDiscontinuity(int gap);

    bool enabled_ = false;
    QTimer *updateTimer_ = nullptr;
    QElapsedTimer uptimeTimer_;

    // Attached receivers (not owned)
    VideoStreamReceiverService *videoReceiver_ = nullptr;
    AudioStreamReceiverService *audioReceiver_ = nullptr;

    // Video statistics
    quint64 videoPacketsReceived_ = 0;
    quint64 videoPacketsLost_ = 0;
    quint64 videoFramesCompleted_ = 0;
    quint64 videoFramesIncomplete_ = 0;
    quint64 videoOutOfOrderPackets_ = 0;
    qint64 lastVideoPacketTimeUs_ = 0;
    RollingStats videoPacketIntervalStats_{StatisticsWindowSize};
    RollingStats videoFrameAssemblyStats_{StatisticsWindowSize};

    // Frame assembly tracking
    quint16 currentFrameNumber_ = 0;
    qint64 currentFrameStartUs_ = 0;

    // Audio statistics
    quint64 audioPacketsReceived_ = 0;
    quint64 audioPacketsLost_ = 0;
    quint64 audioSampleDiscontinuities_ = 0;
    qint64 lastAudioPacketTimeUs_ = 0;
    RollingStats audioPacketIntervalStats_{StatisticsWindowSize};

    std::function<audiostream::PlayoutBuffer::Stats()> audioPlayoutSource_;

    std::function<videostream::FramePlayout::Stats()> videoPlayoutSource_;

    /// Total number of interruptions at each of the latest updates
    std::deque<quint64> interruptionHistory_;
};

#endif  // STREAMINGDIAGNOSTICSSERVICE_H
