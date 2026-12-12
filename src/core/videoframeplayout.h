/**
 * @file videoframeplayout.h
 * @brief Decides when to show which video frame.
 */

#ifndef VIDEOFRAMEPLAYOUT_H
#define VIDEOFRAMEPLAYOUT_H

#include "videostreamcore.h"

#include <QByteArray>

#include <deque>
#include <optional>

namespace videostream {

/// PAL frames per second: clock / (312 lines x 63 cycles)
constexpr double PalFrameRate = 985248.0 / (312 * 63);

/// NTSC frames per second: clock / (263 lines x 65 cycles)
constexpr double NtscFrameRate = 1022727.0 / (263 * 65);

/// A complete frame as the C64 sent it.
struct VideoFrame
{
    QByteArray data;         ///< 4-bit colour indices
    quint16 number = 0;      ///< Wraps around at 0xFFFF
    int height = PalHeight;  ///< PalHeight or NtscHeight
};

/**
 * @brief Holds back video frames so that they can be shown at the rate of the C64.
 *
 * The number of a frame tells when the C64 drew it. Comparing that with the arrivals
 * of many frames gives the usual time of arrival, and every frame is due a fixed
 * delay after that. A frame may therefore arrive late by up to the delay without
 * anyone noticing. The comparison never ends, so it follows the drift between the
 * clock of the C64 and the local one.
 *
 * With a delay of zero, frames are due as soon as they arrive.
 *
 * Time is in milliseconds on any steady clock of the caller.
 */
class FramePlayout
{
public:
    /// More frames than this never wait. It is a good second of video.
    static constexpr size_t MaxWaitingFrames = 64;

    struct Stats
    {
        int waitingFrames = 0;  ///< Frames that arrived but are not due yet
        quint64 stutters = 0;   ///< Times that the picture visibly froze
    };

    /// Sets the time from the usual arrival of a frame to its display. Takes effect at once.
    void setDelay(double ms);

    /// Adds a frame that arrived at @p nowMs. Ignores repeated and overtaken frames.
    void push(const VideoFrame &frame, double nowMs);

    /// Returns the latest frame that is due, and drops those due before it.
    [[nodiscard]] std::optional<VideoFrame> take(double nowMs);

    /// Returns when the next waiting frame is due, or nothing if none is waiting.
    [[nodiscard]] std::optional<double> nextDueMs() const;

    /// Forgets the stream and the counts, but not the delay.
    void reset();

    [[nodiscard]] Stats stats() const;

private:
    struct Waiting
    {
        VideoFrame frame;
        qint64 index = 0;  ///< The frame number without its wraparound
        double arrivedMs = 0.0;
    };

    void startOver(const VideoFrame &frame, double nowMs);
    [[nodiscard]] double usualArrivalOf(qint64 index) const;
    [[nodiscard]] double dueMs(const Waiting &waiting) const;

    double delayMs_ = 0.0;

    bool started_ = false;
    int height_ = PalHeight;
    double periodMs_ = 1000.0 / PalFrameRate;
    quint16 latestNumber_ = 0;
    qint64 latestIndex_ = 0;

    /// Local time at which the frame with index 0 would usually have arrived
    double usualArrivalMs_ = 0.0;

    std::deque<Waiting> waiting_;  ///< In order of index
    std::optional<double> lastShownMs_;
    quint64 stutters_ = 0;
};

}  // namespace videostream

#endif  // VIDEOFRAMEPLAYOUT_H
