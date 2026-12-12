/**
 * @file mockaudioplaybackservice.h
 * @brief Mock audio playback service for testing StreamingService.
 */

#ifndef MOCKAUDIOPLAYBACKSERVICE_H
#define MOCKAUDIOPLAYBACKSERVICE_H

#include "services/iaudioplaybackservice.h"

#include <optional>

/**
 * @brief Mock implementation of IAudioPlaybackService for testing.
 *
 * Records start/stop calls. startResult_ controls whether start() succeeds.
 */
class MockAudioPlaybackService : public IAudioPlaybackService
{
    Q_OBJECT

public:
    explicit MockAudioPlaybackService(QObject *parent = nullptr) : IAudioPlaybackService(parent) {}
    ~MockAudioPlaybackService() override = default;

    bool start() override
    {
        startCalled_++;
        isPlaying_ = startResult_;
        return startResult_;
    }

    void stop() override
    {
        stopCalled_++;
        isPlaying_ = false;
    }

    [[nodiscard]] bool isPlaying() const override { return isPlaying_; }

    void setSourceRate(double hz) override { sourceRate_ = hz; }

    void setPlaybackMode(playbackcore::Mode mode) override { playbackMode_ = mode; }

    void writeSamples(const QByteArray & /*samples*/, int /*sampleCount*/) override {}

    /// @name Mock control methods
    /// @{
    void mockSetStartResult(bool result) { startResult_ = result; }

    [[nodiscard]] int mockStartCallCount() const { return startCalled_; }
    [[nodiscard]] int mockStopCallCount() const { return stopCalled_; }
    /// The last rate set, or 0 when there was none.
    [[nodiscard]] double mockSourceRate() const { return sourceRate_; }
    /// The last mode set, if any.
    [[nodiscard]] std::optional<playbackcore::Mode> mockPlaybackMode() const
    {
        return playbackMode_;
    }
    /// @}

private:
    bool startResult_ = true;
    bool isPlaying_ = false;
    int startCalled_ = 0;
    int stopCalled_ = 0;
    double sourceRate_ = 0.0;
    std::optional<playbackcore::Mode> playbackMode_;
};

#endif  // MOCKAUDIOPLAYBACKSERVICE_H
