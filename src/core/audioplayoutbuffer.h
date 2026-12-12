/**
 * @file audioplayoutbuffer.h
 * @brief The reserve of audio that hides network pauses from the listener.
 */

#ifndef AUDIOPLAYOUTBUFFER_H
#define AUDIOPLAYOUTBUFFER_H

#include "audiostreamcore.h"
#include "playbackcore.h"

#include <QByteArray>

#include <array>
#include <deque>

namespace audiostream {

/**
 * @brief Buffers source audio and plays it out at the rate of the audio device.
 *
 * Audio is written as it arrives from the network and read as the audio device
 * needs it. Nothing plays until a reserve has built up, which then covers the
 * pauses between arrivals. When the reserve runs out, playback fades out, builds
 * the reserve again and fades back in.
 *
 * The clocks of the C64 and of the audio device differ, so the reserve would
 * slowly grow or drain. Playback resamples from the one rate to the other, and
 * turns the speed up or down by an inaudible amount to hold the reserve at its
 * target.
 *
 * Reads always succeed: where there is no audio they deliver silence.
 * Not thread-safe.
 */
class PlayoutBuffer
{
public:
    /// Largest change of speed used to steer the reserve.
    static constexpr double MaxSpeedCorrection = 0.005;

    struct Stats
    {
        int reserveMs = 0;      ///< Audio waiting to be played
        int targetMs = 0;       ///< What the reserve is steered to
        quint64 underruns = 0;  ///< Times that playback ran out of audio
        quint64 trims = 0;      ///< Times that an excessive reserve was cut back
    };

    /// Sets the rate at which the C64 produces audio. Takes effect while playing.
    void setSourceRate(double hz) { sourceRate_ = hz; }

    /// Sets what read() delivers: 16-bit samples at @p hz, with one or two channels.
    void setSinkFormat(int hz, int channels);

    /**
     * @brief Sets how much audio to hold back. Takes effect while playing, without a click.
     *
     * To grow the reserve, playback fades out until enough audio has arrived. To shrink
     * it, playback skips ahead. Neither counts as an underrun or a trim.
     *
     * @param targetMs The reserve, which must exceed the pauses in arrivals to hide them.
     * @param maxMs A reserve above this is only delay, and is cut back to the target.
     */
    void setReserve(int targetMs, int maxMs);

    /// Drops all audio and counts from zero again. Keeps the rates and the reserve settings.
    void reset();

    /// Adds interleaved 16-bit little-endian stereo samples.
    void write(const QByteArray &samples);

    /**
     * @brief Delivers the next samples for the audio device, in native byte order.
     * @param maxBytes Room in @p data. Only whole frames are delivered.
     * @return Bytes delivered: every whole frame that fits.
     */
    qint64 read(char *data, qint64 maxBytes);

    [[nodiscard]] bool isPlaying() const { return playing_; }
    [[nodiscard]] Stats stats() const;

private:
    using Frame = std::array<float, 2>;

    [[nodiscard]] qsizetype sourceFrames(int milliseconds) const;
    [[nodiscard]] double nextStep(qint64 framesToRead);
    [[nodiscard]] Frame nextFrame(double step);
    [[nodiscard]] Frame interpolate() const;
    void fadeOutAndRefill();
    void skipToTarget();

    double sourceRate_ = PalSampleRate;
    int sinkRate_ = 48000;
    int sinkChannels_ = 2;
    int targetMs_ = playbackcore::timing(playbackcore::Mode::Smooth).reserveMs;
    int maxReserveMs_ = playbackcore::timing(playbackcore::Mode::Smooth).maxReserveMs;

    /// Frames waiting to be played. Playback is between the second and the third.
    std::deque<Frame> frames_;
    double position_ = 0.0;         ///< How far it is from the second to the third, 0 to 1
    double smoothedReserve_ = 0.0;  ///< In source frames, with the pattern of arrivals averaged out

    bool playing_ = false;
    float gain_ = 0.0F;   ///< Fades playback in
    Frame lastOutput_{};  ///< What a fade-out starts from
    Frame fadeOutFrom_{};
    int fadeOutFramesLeft_ = 0;

    quint64 underruns_ = 0;
    quint64 trims_ = 0;
};

}  // namespace audiostream

#endif  // AUDIOPLAYOUTBUFFER_H
