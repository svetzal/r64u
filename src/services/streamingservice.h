#ifndef STREAMINGSERVICE_H
#define STREAMINGSERVICE_H

#include "ierroremitter.h"

#include "core/playbackcore.h"

#include <QString>

#include <chrono>

class DeviceConnectionManager;
class IStreamControlService;
class IVideoStreamReceiverService;
class IAudioStreamReceiverService;
class IAudioPlaybackService;
class INetworkInterfaceProvider;
class VideoStreamReceiverService;
class AudioStreamReceiverService;
class KeyboardInputService;
class StreamingDiagnosticsService;
class QTimer;

/**
 * @brief Service for C64 Ultimate streaming.
 *
 * This class coordinates all streaming-related services:
 * - Stream control (start/stop commands)
 * - Video stream reception
 * - Audio stream reception
 * - Audio playback
 * - Keyboard input
 *
 * It provides a clean interface for starting and stopping streaming,
 * and exposes signals for UI updates.
 *
 * Dependencies are injected via the constructor for testability.
 * Use the @c createDefault() factory method for production use.
 *
 * @par Example usage (production):
 * @code
 * StreamingService *manager = StreamingService::createDefault(deviceConnection, this);
 *
 * connect(manager, &StreamingService::streamingStarted,
 *         this, &MyClass::onStreamingStarted);
 *
 * manager->startStreaming();
 * @endcode
 */
class StreamingService : public IErrorEmitter
{
    Q_OBJECT

public:
    /// How long a stream the device has accepted may go without video before it is given up.
    static constexpr std::chrono::milliseconds DefaultVideoWaitTimeout{5000};

    /**
     * @brief Constructs a streaming manager with injected dependencies.
     *
     * All pointer dependencies are non-owned (caller retains ownership unless
     * they have a Qt parent set that would cause deletion). The concrete types
     * for @p videoReceiver and @p audioReceiver are also accessible via the
     * typed accessors for signal/slot connections in UI code.
     *
     * @param connection Device connection for REST client access.
     * @param streamControl Stream control client (owned by caller or Qt parent).
     * @param videoReceiver Video stream receiver (owned by caller or Qt parent).
     * @param audioReceiver Audio stream receiver (owned by caller or Qt parent).
     * @param audioPlayback Audio playback service (owned by caller or Qt parent).
     * @param keyboardInput Keyboard input service (owned by caller or Qt parent).
     * @param networkProvider Network interface provider (owned by StreamingService when created via
     * createDefault; caller-owned when injected directly).
     * @param parent Optional parent QObject for memory management.
     */
    explicit StreamingService(
        DeviceConnectionManager *connection, IStreamControlService *streamControl,
        IVideoStreamReceiverService *videoReceiver, IAudioStreamReceiverService *audioReceiver,
        IAudioPlaybackService *audioPlayback, KeyboardInputService *keyboardInput,
        INetworkInterfaceProvider *networkProvider, QObject *parent = nullptr);

    /**
     * @brief Factory method that creates a StreamingService with production dependencies.
     *
     * Creates concrete implementations (StreamControlService, VideoStreamReceiverService, etc.)
     * and wires them together. This is the preferred way to create a StreamingService
     * in production code.
     *
     * @param connection Device connection for network and REST client access.
     * @param parent Optional parent QObject for memory management.
     * @return A fully configured StreamingService owning its dependencies.
     */
    static StreamingService *createDefault(DeviceConnectionManager *connection,
                                           QObject *parent = nullptr);

    /**
     * @brief Destructor. If streaming, tells the device to stop and releases
     * receivers and playback, without emitting any signal.
     */
    ~StreamingService() override;

    /**
     * @brief Returns whether streaming is currently active.
     * @return true if streaming, false otherwise.
     */
    [[nodiscard]] bool isStreaming() const { return isStreaming_; }

    /**
     * @brief Starts video and audio streaming.
     *
     * Binds UDP receivers, starts audio playback, and sends stream
     * start requests to the device. If the device refuses them, or accepts them but
     * no video arrives within the video wait timeout, the stream is stopped,
     * streamUnavailable() is emitted and one warning is reported.
     *
     * @return true if streaming started successfully, false on error.
     */
    bool startStreaming();

    /**
     * @brief Stops video and audio streaming.
     *
     * Sends stop commands, closes receivers, stops audio playback, and releases every
     * key held on the C64.
     */
    void stopStreaming();

    /**
     * @brief Stops streaming as the application exits, giving the device time to hear it.
     *
     * The device keeps streaming, and keeps holding keys down, until told to stop, and
     * the commands for that only travel while the event loop runs. If streaming, this
     * stops as stopStreaming() does; then, whether or not it was streaming, it releases
     * every key held on the C64 and runs a local event loop (ignoring user input) until
     * every stream control command and key release has settled or @p timeout elapses, so
     * an unreachable device cannot hold up the exit.
     *
     * @param timeout Longest time to wait for the commands to settle.
     * @return true if every command settled (delivered or failed) in time.
     */
    bool stopStreamingBeforeExit(std::chrono::milliseconds timeout);

    /**
     * @brief Overrides how long to wait for video once the device has accepted the stream.
     * @param timeout Wait applied from the next start on (default: DefaultVideoWaitTimeout).
     */
    void setVideoWaitTimeout(std::chrono::milliseconds timeout);

    /**
     * @brief Sets how much delay the sound may have in return for hiding network pauses.
     *
     * The display shows the video, so whoever sets this must set the same mode there.
     * @param mode Takes effect at once, also while streaming, and lasts until changed.
     */
    void setPlaybackMode(playbackcore::Mode mode);

    /**
     * @brief Returns the audio playback service.
     * @return Pointer to the audio playback service interface.
     */
    [[nodiscard]] IAudioPlaybackService *audioPlayback() const { return audioPlayback_; }

    /**
     * @brief Returns the video receiver for UI signal connections.
     * @return Pointer to the concrete VideoStreamReceiverService (may be nullptr in tests).
     */
    [[nodiscard]] VideoStreamReceiverService *videoReceiver() const
    {
        return concreteVideoReceiver_;
    }

    /**
     * @brief Returns the keyboard input service for UI connection.
     * @return Pointer to the keyboard input service.
     */
    [[nodiscard]] KeyboardInputService *keyboardInput() const { return keyboardInput_; }

    /**
     * @brief Returns the audio receiver for recording support.
     * @return Pointer to the concrete AudioStreamReceiverService (may be nullptr in tests).
     */
    [[nodiscard]] AudioStreamReceiverService *audioReceiver() const
    {
        return concreteAudioReceiver_;
    }

    /**
     * @brief Returns the streaming diagnostics service.
     * @return Pointer to the diagnostics service.
     */
    [[nodiscard]] StreamingDiagnosticsService *diagnostics() const { return diagnostics_; }

signals:
    /**
     * @brief Emitted when streaming has started successfully.
     * @param targetHost The local IP address receiving the stream.
     */
    void streamingStarted(const QString &targetHost);

    /**
     * @brief Emitted when streaming has stopped.
     */
    void streamingStopped();

    /**
     * @brief Emitted after streamingStopped() when a stream did not start or sent no video.
     *
     * Lets a display keep the explanation on screen. It is not an error path of
     * its own: the same failure is reported to the user through errorReported().
     * @param explanation User-facing text naming the likely cause and remedy.
     */
    void streamUnavailable(const QString &explanation);

    /**
     * @brief Emitted when video format is detected.
     * @param format Format identifier (0=unknown, 1=PAL, 2=NTSC).
     */
    void videoFormatDetected(int format);

private slots:
    void onVideoFormatDetected(int format);

private:
    friend class TestStreamingService;

    [[nodiscard]] QString findLocalHostForDevice() const;

    /// Opens the receivers and playback and asks the device to stream to @p targetHost.
    bool openStreams(const QString &targetHost);

    void onStreamsAccepted();
    void onStartFailed(const QString &deviceError);
    void onVideoArrived();
    void onVideoWaitExpired();

    /// Stops the stream and tells the user why, once.
    void giveUp(const QString &explanation);

    /// Sends the device stop commands and closes receivers and playback. Emits nothing.
    void releaseStreamingResources();

    // Non-owned dependency
    DeviceConnectionManager *deviceConnection_ = nullptr;

    // Injected streaming service interfaces (lifetime managed via Qt parent/child)
    IStreamControlService *streamControl_ = nullptr;
    IVideoStreamReceiverService *videoReceiver_ = nullptr;
    IAudioStreamReceiverService *audioReceiver_ = nullptr;
    IAudioPlaybackService *audioPlayback_ = nullptr;
    KeyboardInputService *keyboardInput_ = nullptr;

    // Owned network provider (not a QObject; deleted explicitly in destructor)
    INetworkInterfaceProvider *networkProvider_ = nullptr;

    // Concrete typed pointers (may be nullptr when using mocks in tests)
    VideoStreamReceiverService *concreteVideoReceiver_ = nullptr;
    AudioStreamReceiverService *concreteAudioReceiver_ = nullptr;

    // Owned streaming services (created by createDefault)
    StreamingDiagnosticsService *diagnostics_ = nullptr;

    /// Runs from the device's acceptance until the first video arrives or streaming stops.
    QTimer *videoWaitTimer_ = nullptr;

    // State
    bool isStreaming_ = false;
    bool videoArrived_ = false;  ///< Since the latest start
    QString currentTargetHost_;
};

#endif  // STREAMINGSERVICE_H
