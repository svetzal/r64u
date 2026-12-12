/**
 * @file playbackcore.h
 * @brief The choice between quick and undisturbed playback of the C64's streams.
 */

#ifndef PLAYBACKCORE_H
#define PLAYBACKCORE_H

#include <QtGlobal>

#include <algorithm>

namespace playbackcore {

/// How much delay to accept in return for hiding pauses in the network. Values are persisted.
enum class Mode {
    LowLatency = 0,  ///< Play at once; a pause in the network can be seen and heard
    Smooth = 1       ///< Play a moment later; ordinary pauses go unnoticed
};

/// The delays that make up a mode. Sound and picture must both follow the same set.
struct Timing
{
    int reserveMs;     ///< Sound held back to cover pauses in arrivals
    int maxReserveMs;  ///< A reserve above this is only delay, and is cut back
    int sinkBufferMs;  ///< Sound queued in the audio output, behind the reserve
    int videoDelayMs;  ///< Time from arrival to display of a frame. 0 shows frames at once

    [[nodiscard]] constexpr int audioDelayMs() const { return reserveMs + sinkBufferMs; }
};

/**
 * @brief Returns the delays of a mode.
 *
 * Smooth has to bridge the pauses of up to 124 ms that a Mac on Wi-Fi makes about
 * twice a second, with some 50 ms to spare. Low latency only covers the spread of
 * ordinary arrivals and the 10 ms steps in which the audio output takes sound.
 */
[[nodiscard]] constexpr Timing timing(Mode mode)
{
    if (mode == Mode::LowLatency) {
        return {40, 120, 30, 0};
    }
    constexpr int ReserveMs = 200;
    constexpr int SinkBufferMs = 80;
    return {ReserveMs, 450, SinkBufferMs, ReserveMs + SinkBufferMs};
}

/// Returns the mode that was saved as @p value, or Smooth if it is not a mode.
[[nodiscard]] constexpr Mode modeFromInt(int value)
{
    return value == static_cast<int>(Mode::LowLatency) ? Mode::LowLatency : Mode::Smooth;
}

/**
 * @brief Returns how much sound an output should take to have @p wantedBytes queued.
 * @param bufferBytes Size of the output's own buffer.
 * @param freeBytes Free room in that buffer. An output only asks for sound while it has
 *        room, so 0 means that it cannot tell, and gets everything it asks for.
 * @param wantedBytes Amount to keep queued.
 */
[[nodiscard]] constexpr qint64 bytesToQueue(qint64 bufferBytes, qint64 freeBytes,
                                            qint64 wantedBytes)
{
    if (freeBytes <= 0) {
        return bufferBytes;
    }
    return std::max<qint64>(0, wantedBytes - (bufferBytes - freeBytes));
}

}  // namespace playbackcore

#endif  // PLAYBACKCORE_H
