/**
 * @file audiopacketsequencer.h
 * @brief Turns audio packets as the network delivers them into gapless audio.
 */

#ifndef AUDIOPACKETSEQUENCER_H
#define AUDIOPACKETSEQUENCER_H

#include <QByteArray>

#include <array>
#include <map>

namespace audiostream {

/**
 * @brief Restores the order of audio packets and fills in the ones that never arrive.
 *
 * A packet that arrives in order passes straight through. One that arrives early
 * waits briefly for those before it. When they do not come, they are replaced by a
 * fill of the same length, so that later audio keeps its place in time. A fill fades
 * from the sound before it to silence and back in to the sound after it.
 */
class PacketSequencer
{
public:
    /// Packets a missing one may lag behind before it counts as lost (16 ms).
    static constexpr int ReorderWindow = 4;

    /// Longest fill (100 ms). Playback has run dry by then, so more would only add delay.
    static constexpr int MaxFilledPackets = 25;

    /// A jump further ahead than this means that the device restarted its counter.
    static constexpr int MaxForwardJump = 1000;

    /// A packet at most this far behind is late or a duplicate; further means a restart.
    static constexpr int MaxLateness = 16;

    struct Output
    {
        QByteArray samples;   ///< Audio that is now in order: whole packets, or empty
        int packetsLost = 0;  ///< Packets given up on by this call
    };

    /**
     * @brief Accepts the next packet from the network.
     * @param sequenceNumber The packet's counter, which wraps at 16 bits.
     * @param payload Interleaved 16-bit little-endian stereo samples.
     */
    [[nodiscard]] Output push(quint16 sequenceNumber, const QByteArray &payload);

    /// Forgets everything, for a new stream.
    void reset();

private:
    using Frame = std::array<qint16, 2>;

    void restartAt(quint16 sequenceNumber, Output &output);
    void release(Output &output, bool giveUpOnMissing);
    void appendFill(QByteArray &samples, qint64 packets, const QByteArray &next) const;
    void append(QByteArray &samples, const QByteArray &payload);

    bool started_ = false;
    qint64 expected_ = 0;                   ///< Unwrapped number of the next packet to pass on
    std::map<qint64, QByteArray> waiting_;  ///< Early packets, by unwrapped number
    Frame lastFrame_{};
};

}  // namespace audiostream

#endif  // AUDIOPACKETSEQUENCER_H
