/**
 * @file audioplayoutbuffer.cpp
 * @brief Implementation of the audio playout reserve.
 */

#include "audioplayoutbuffer.h"

#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace audiostream {

namespace {

/// Frames that interpolation needs: one before the position and two after.
constexpr qsizetype InterpolationFrames = 4;

/// Length of the fades around an underrun, in sink frames (5 ms at 48 kHz).
constexpr int FadeFrames = 240;

/// Length of the crossfade over a cut, in source frames (10 ms).
constexpr qsizetype CrossfadeFrames = 480;

/// Averages out the pattern of pauses and bursts, which repeats about twice a second.
constexpr double SmoothingSeconds = 4.0;

/// Time in which the speed correction would remove a deviation from the target.
constexpr double CorrectionSeconds = 20.0;

qint16 toSample(float value)
{
    return static_cast<qint16>(std::lround(std::clamp(value, -32768.0F, 32767.0F)));
}

/// Catmull-Rom interpolation between @p b and @p c. A straight line would dull high
/// notes at half-way positions, and playback passes one about 60 times a second.
float cubic(float a, float b, float c, float d, float t)
{
    return b + (0.5F * t *
                ((c - a) + (t * (((2.0F * a) - (5.0F * b) + (4.0F * c) - d) +
                                 (t * ((3.0F * (b - c)) + d - a))))));
}

}  // namespace

void PlayoutBuffer::setSinkFormat(int hz, int channels)
{
    sinkRate_ = hz;
    sinkChannels_ = channels;
}

void PlayoutBuffer::setReserve(int targetMs, int maxMs)
{
    const bool shrinks = targetMs < targetMs_;
    const bool grows = targetMs > targetMs_;
    targetMs_ = targetMs;
    maxReserveMs_ = maxMs;
    if (!playing_) {
        return;
    }

    const auto reserve = static_cast<qsizetype>(frames_.size());
    if (shrinks && reserve > sourceFrames(targetMs_)) {
        skipToTarget();
    } else if (grows && reserve < sourceFrames(targetMs_)) {
        fadeOutAndRefill();
    }
}

void PlayoutBuffer::reset()
{
    frames_.clear();
    position_ = 0.0;
    smoothedReserve_ = 0.0;
    playing_ = false;
    gain_ = 0.0F;
    lastOutput_ = {};
    fadeOutFrom_ = {};
    fadeOutFramesLeft_ = 0;
    underruns_ = 0;
    trims_ = 0;
}

void PlayoutBuffer::write(const QByteArray &samples)
{
    const char *data = samples.constData();
    for (qsizetype i = 0; i + BytesPerSample <= samples.size(); i += BytesPerSample) {
        frames_.push_back({static_cast<float>(qFromLittleEndian<qint16>(data + i)),
                           static_cast<float>(qFromLittleEndian<qint16>(data + i + 2))});
    }

    // read() normally keeps the bound. Twice the bound means that nothing reads.
    if (static_cast<qsizetype>(frames_.size()) > 2 * sourceFrames(maxReserveMs_)) {
        skipToTarget();
        ++trims_;
    }
}

qint64 PlayoutBuffer::read(char *data, qint64 maxBytes)
{
    const qint64 bytesPerFrame = sinkChannels_ * static_cast<qint64>(sizeof(qint16));
    const qint64 frameCount = maxBytes / bytesPerFrame;

    const auto excess = static_cast<qsizetype>(frames_.size()) - sourceFrames(targetMs_);
    if (!playing_ && excess >= 0) {
        // A burst may have overfilled the reserve. Nobody hears it cut back now.
        frames_.erase(frames_.begin(), frames_.begin() + excess);
        playing_ = true;
        gain_ = 0.0F;
        smoothedReserve_ = static_cast<double>(frames_.size());
    }

    const double step = nextStep(frameCount);
    for (qint64 i = 0; i < frameCount; ++i) {
        const Frame frame = nextFrame(step);
        const std::array<qint16, 2> out =
            sinkChannels_ == 1 ? std::array<qint16, 2>{toSample((frame[0] + frame[1]) / 2.0F), 0}
                               : std::array<qint16, 2>{toSample(frame[0]), toSample(frame[1])};
        std::memcpy(data + (i * bytesPerFrame), out.data(), static_cast<size_t>(bytesPerFrame));
    }

    // After the read, because a stalled reader catches up with one large read
    if (static_cast<qsizetype>(frames_.size()) > sourceFrames(maxReserveMs_)) {
        skipToTarget();
        ++trims_;
    }
    return frameCount * bytesPerFrame;
}

PlayoutBuffer::Stats PlayoutBuffer::stats() const
{
    const double reserveMs = 1000.0 * static_cast<double>(frames_.size()) / sourceRate_;
    return {static_cast<int>(std::lround(reserveMs)), targetMs_, underruns_, trims_};
}

qsizetype PlayoutBuffer::sourceFrames(int milliseconds) const
{
    return static_cast<qsizetype>(sourceRate_ * milliseconds / 1000.0);
}

double PlayoutBuffer::nextStep(qint64 framesToRead)
{
    const double nominal = sourceRate_ / sinkRate_;
    if (!playing_) {
        return nominal;
    }

    const double seconds = static_cast<double>(framesToRead) / sinkRate_;
    const double weight = 1.0 - std::exp(-seconds / SmoothingSeconds);
    smoothedReserve_ += weight * (static_cast<double>(frames_.size()) - smoothedReserve_);

    const double excessSeconds =
        (smoothedReserve_ - static_cast<double>(sourceFrames(targetMs_))) / sourceRate_;
    const double correction =
        std::clamp(excessSeconds / CorrectionSeconds, -MaxSpeedCorrection, MaxSpeedCorrection);
    return nominal * (1.0 + correction);
}

PlayoutBuffer::Frame PlayoutBuffer::nextFrame(double step)
{
    if (playing_ && static_cast<qsizetype>(frames_.size()) < InterpolationFrames) {
        ++underruns_;
        fadeOutAndRefill();
    }

    Frame out{};
    if (playing_) {
        gain_ = std::min(1.0F, gain_ + (1.0F / FadeFrames));
        out = interpolate();
        out[0] *= gain_;
        out[1] *= gain_;

        position_ += step;
        while (position_ >= 1.0 && !frames_.empty()) {
            frames_.pop_front();
            position_ -= 1.0;
        }
    }
    if (fadeOutFramesLeft_ > 0) {
        --fadeOutFramesLeft_;
        const float fade = static_cast<float>(fadeOutFramesLeft_) / FadeFrames;
        out[0] += fadeOutFrom_[0] * fade;
        out[1] += fadeOutFrom_[1] * fade;
    }
    lastOutput_ = out;
    return out;
}

PlayoutBuffer::Frame PlayoutBuffer::interpolate() const
{
    const auto t = static_cast<float>(position_);
    Frame out{};
    for (size_t channel = 0; channel < out.size(); ++channel) {
        out[channel] = cubic(frames_[0][channel], frames_[1][channel], frames_[2][channel],
                             frames_[3][channel], t);
    }
    return out;
}

void PlayoutBuffer::fadeOutAndRefill()
{
    playing_ = false;
    fadeOutFrom_ = lastOutput_;
    fadeOutFramesLeft_ = FadeFrames;
}

void PlayoutBuffer::skipToTarget()
{
    const auto target = sourceFrames(targetMs_);
    const auto excess = static_cast<qsizetype>(frames_.size()) - target;

    // Blend what would have played next into what will play instead
    for (qsizetype i = 0; i < CrossfadeFrames; ++i) {
        const float weight = static_cast<float>(i) / CrossfadeFrames;
        const Frame &before = frames_[static_cast<size_t>(i)];
        Frame &after = frames_[static_cast<size_t>(i + excess)];
        after[0] = (before[0] * (1.0F - weight)) + (after[0] * weight);
        after[1] = (before[1] * (1.0F - weight)) + (after[1] * weight);
    }
    frames_.erase(frames_.begin(), frames_.begin() + excess);
    smoothedReserve_ = static_cast<double>(target);
}

}  // namespace audiostream
