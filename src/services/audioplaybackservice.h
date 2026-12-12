#ifndef AUDIOPLAYBACKSERVICE_H
#define AUDIOPLAYBACKSERVICE_H

#include "iaudioplaybackservice.h"

#include "core/audioplayoutbuffer.h"

#include <QAudioFormat>
#include <QAudioSink>
#include <QByteArray>
#include <QIODevice>

#include <functional>
#include <memory>
#include <optional>

/**
 * @brief Service for audio playback using Qt Multimedia.
 *
 * This class plays the 16-bit stereo samples from the C64 Ultimate device. Samples
 * may be written in bursts: an audiostream::PlayoutBuffer evens them out and
 * converts them from the rate of the C64 to that of the audio output.
 *
 * The audio output pulls what it needs from that buffer, on the thread of this
 * object. Between pulls it lives off what is queued in its own buffer. How much that
 * is depends on the playback mode: in the smooth mode this thread may be busy for about
 * 50 ms without interrupting the sound, in the low latency mode for about 20 ms.
 *
 * @par Example usage:
 * @code
 * AudioPlaybackService *playback = new AudioPlaybackService(this);
 *
 * if (playback->start()) {
 *     // Connect to audio receiver
 *     connect(receiver, &AudioStreamReceiverService::samplesReady,
 *             playback, &AudioPlaybackService::writeSamples);
 * }
 * @endcode
 */
class AudioPlaybackService : public IAudioPlaybackService
{
    Q_OBJECT

public:
    /// The standard rate closest to that of C64 audio.
    static constexpr int DefaultSampleRate = 48000;

    explicit AudioPlaybackService(QObject *parent = nullptr);
    /// Stops playback without emitting playbackStateChanged.
    ~AudioPlaybackService() override;

    bool start() override;
    void stop() override;
    [[nodiscard]] bool isPlaying() const override { return isPlaying_; }
    void setSourceRate(double hz) override;
    void setPlaybackMode(playbackcore::Mode mode) override;

    void setVolume(qreal volume);
    [[nodiscard]] qreal volume() const;

    /// The state of the reserve since start(). Counts every audible interruption.
    [[nodiscard]] audiostream::PlayoutBuffer::Stats stats() const;

    /**
     * @brief Chooses the 16-bit format that an audio output supports and suits C64 audio best.
     * @param preferredRate The rate that the output prefers.
     * @param isSupported Tells whether the output supports a format.
     * @return The format, or std::nullopt if the output supports none that this service can play.
     */
    [[nodiscard]] static std::optional<QAudioFormat>
    chooseFormat(int preferredRate, const std::function<bool(const QAudioFormat &)> &isSupported);

public slots:
    /**
     * @brief Adds audio samples for playback, at any time and in any amount.
     * @param samples Interleaved stereo samples (16-bit signed, little-endian).
     * @param sampleCount Number of stereo sample pairs.
     */
    void writeSamples(const QByteArray &samples, int sampleCount) override;

signals:
    void playbackStateChanged(bool playing);

private slots:
    void onStateChanged(QAudio::State state);

private:
    /// Creates and starts the audio sink. Returns why it failed, or an empty string.
    [[nodiscard]] QString openSink();
    /// Called as the audio sink asks for sound. Returns how many bytes it should take.
    [[nodiscard]] qint64 sinkDemand();
    /// Stops and releases the audio sink. Emits nothing.
    void releaseSink();

    audiostream::PlayoutBuffer playout_;
    quint64 sinkUnderruns_ = 0;
    playbackcore::Timing timing_ = playbackcore::timing(playbackcore::Mode::Smooth);

    std::unique_ptr<QIODevice> playoutDevice_;  ///< Reads from playout_; outlives the sink
    std::unique_ptr<QAudioSink> audioSink_;

    qreal volume_ = 1.0;
    bool isPlaying_ = false;
};

#endif  // AUDIOPLAYBACKSERVICE_H
