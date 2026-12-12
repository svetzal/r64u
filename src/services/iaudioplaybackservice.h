#ifndef IAUDIOPLAYBACKSERVICE_H
#define IAUDIOPLAYBACKSERVICE_H

#include "ierroremitter.h"

#include "core/playbackcore.h"

#include <QByteArray>

/**
 * @brief Abstract interface for C64 Ultimate audio playback.
 */
class IAudioPlaybackService : public IErrorEmitter
{
    Q_OBJECT

public:
    explicit IAudioPlaybackService(QObject *parent = nullptr);
    ~IAudioPlaybackService() override = default;

    /**
     * @brief Starts audio playback.
     * @return true if playback started successfully, false otherwise.
     */
    virtual bool start() = 0;

    /**
     * @brief Stops audio playback.
     */
    virtual void stop() = 0;

    /**
     * @brief Returns whether audio is currently playing.
     * @return true if playing, false otherwise.
     */
    [[nodiscard]] virtual bool isPlaying() const = 0;

    /**
     * @brief Sets the rate at which the C64 produces samples.
     * @param hz The rate, which depends on the video standard. It outlasts stop().
     */
    virtual void setSourceRate(double hz) = 0;

    /**
     * @brief Sets how much sound to hold back to cover pauses in the network.
     * @param mode Takes effect at once, also while playing. It outlasts stop().
     */
    virtual void setPlaybackMode(playbackcore::Mode mode) = 0;

public slots:
    /**
     * @brief Adds audio samples for playback, at any time and in any amount.
     * @param samples Interleaved stereo samples (16-bit signed, little-endian).
     * @param sampleCount Number of stereo sample pairs.
     */
    virtual void writeSamples(const QByteArray &samples, int sampleCount) = 0;
};

#endif  // IAUDIOPLAYBACKSERVICE_H
