/**
 * @file audiopacketsequencer.cpp
 * @brief Implementation of audio packet ordering and loss concealment.
 */

#include "audiopacketsequencer.h"

#include "audiostreamcore.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>

namespace audiostream {

namespace {

constexpr int FillFadeFrames = SamplesPerPacket / 2;  // 2 ms
constexpr int Channels = 2;

std::array<qint16, Channels> readFrame(const char *data)
{
    return {qFromLittleEndian<qint16>(data), qFromLittleEndian<qint16>(data + sizeof(qint16))};
}

/// 1 next to the edge of a fill, falling to 0 over the length of the fade.
double nearness(qint64 framesFromEdge)
{
    return std::max(0.0, 1.0 - (static_cast<double>(framesFromEdge) / FillFadeFrames));
}

}  // namespace

PacketSequencer::Output PacketSequencer::push(quint16 sequenceNumber, const QByteArray &payload)
{
    Output output;
    if (!started_) {
        started_ = true;
        expected_ = sequenceNumber;
    }

    auto distance = static_cast<qint16>(sequenceNumber - static_cast<quint16>(expected_));
    if (distance < -MaxLateness || distance > MaxForwardJump) {
        restartAt(sequenceNumber, output);
        distance = 0;
        // The two counters say nothing about the time between them: just join the sound
        appendFill(output.samples, 1, payload);
    } else if (distance < 0) {
        return output;
    }

    waiting_.emplace(expected_ + distance, payload);
    release(output, false);
    return output;
}

void PacketSequencer::reset()
{
    started_ = false;
    waiting_.clear();
    lastFrame_ = {};
}

void PacketSequencer::restartAt(quint16 sequenceNumber, Output &output)
{
    release(output, true);
    expected_ = sequenceNumber;
}

void PacketSequencer::release(Output &output, bool giveUpOnMissing)
{
    while (!waiting_.empty()) {
        const auto first = waiting_.begin();
        const qint64 missing = first->first - expected_;
        if (missing > 0) {
            const qint64 newestLead = waiting_.rbegin()->first - expected_;
            if (!giveUpOnMissing && newestLead < ReorderWindow) {
                return;
            }
            output.packetsLost += static_cast<int>(missing);
            appendFill(output.samples, std::min<qint64>(missing, MaxFilledPackets), first->second);
        }
        append(output.samples, first->second);
        expected_ = first->first + 1;
        waiting_.erase(first);
    }
}

void PacketSequencer::appendFill(QByteArray &samples, qint64 packets, const QByteArray &next) const
{
    const Frame nextFrame = readFrame(next.constData());
    const qint64 frames = packets * SamplesPerPacket;

    for (qint64 i = 0; i < frames; ++i) {
        const double before = nearness(i + 1);
        const double after = nearness(frames - i);
        for (int channel = 0; channel < Channels; ++channel) {
            const double value = (lastFrame_[channel] * before) + (nextFrame[channel] * after);
            const qint16 sample = qToLittleEndian(static_cast<qint16>(std::lround(value)));
            samples.append(reinterpret_cast<const char *>(&sample), sizeof(sample));
        }
    }
}

void PacketSequencer::append(QByteArray &samples, const QByteArray &payload)
{
    samples.append(payload);
    lastFrame_ = readFrame(payload.constData() + payload.size() - BytesPerSample);
}

}  // namespace audiostream
