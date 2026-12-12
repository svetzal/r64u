/**
 * @file videoframeplayout.cpp
 * @brief Implementation of the timing of video frames.
 */

#include "videoframeplayout.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace videostream {

namespace {

/// Averages out the pattern of pauses and bursts, as the audio reserve does.
constexpr double SmoothingMs = 4000.0;

/// A frame number this far ahead, or an arrival this unusual, means a new stream.
constexpr int MaxFramesAhead = 100;
constexpr double MaxArrivalErrorMs = 1000.0;

/// A frame number further back than this means a new stream, not an overtaken frame.
constexpr int MaxFramesBack = 10;

/// A gap of more frame periods than this is a visible freeze. One lost frame is not.
constexpr double StutterPeriods = 2.5;

}  // namespace

void FramePlayout::setDelay(double ms)
{
    if (delayMs_ != ms) {
        delayMs_ = ms;
        lastShownMs_.reset();  // the gap that the change makes is not a stutter
    }
}

void FramePlayout::push(const VideoFrame &frame, double nowMs)
{
    // As a signed number, the difference is right across the wraparound
    const int ahead = static_cast<qint16>(frame.number - latestNumber_);
    if (started_ && ahead <= 0 && ahead >= -MaxFramesBack) {
        return;
    }

    const double errorMs = nowMs - usualArrivalOf(latestIndex_ + ahead);
    if (!started_ || frame.height != height_ || ahead < 0 || ahead > MaxFramesAhead ||
        std::abs(errorMs) > MaxArrivalErrorMs) {
        startOver(frame, nowMs);
    } else {
        latestNumber_ = frame.number;
        latestIndex_ += ahead;
        usualArrivalMs_ += errorMs * (1.0 - std::exp(-ahead * periodMs_ / SmoothingMs));
    }

    waiting_.push_back({frame, latestIndex_, nowMs});
    if (waiting_.size() > MaxWaitingFrames) {
        waiting_.pop_front();
    }
}

std::optional<VideoFrame> FramePlayout::take(double nowMs)
{
    const auto firstNotDue = std::find_if(waiting_.begin(), waiting_.end(),
                                          [&](const auto &next) { return dueMs(next) > nowMs; });
    if (firstNotDue == waiting_.begin()) {
        return std::nullopt;
    }

    VideoFrame frame = std::prev(firstNotDue)->frame;
    waiting_.erase(waiting_.begin(), firstNotDue);

    if (lastShownMs_ && nowMs - *lastShownMs_ > StutterPeriods * periodMs_) {
        ++stutters_;
    }
    lastShownMs_ = nowMs;
    return frame;
}

std::optional<double> FramePlayout::nextDueMs() const
{
    if (waiting_.empty()) {
        return std::nullopt;
    }
    return dueMs(waiting_.front());
}

void FramePlayout::reset()
{
    started_ = false;
    waiting_.clear();
    lastShownMs_.reset();
    stutters_ = 0;
}

FramePlayout::Stats FramePlayout::stats() const
{
    return {static_cast<int>(waiting_.size()), stutters_};
}

void FramePlayout::startOver(const VideoFrame &frame, double nowMs)
{
    started_ = true;
    height_ = frame.height;
    periodMs_ = 1000.0 / (height_ == NtscHeight ? NtscFrameRate : PalFrameRate);
    latestNumber_ = frame.number;
    latestIndex_ = 0;
    usualArrivalMs_ = nowMs;
    waiting_.clear();
    lastShownMs_.reset();
}

double FramePlayout::usualArrivalOf(qint64 index) const
{
    return usualArrivalMs_ + (static_cast<double>(index) * periodMs_);
}

double FramePlayout::dueMs(const Waiting &waiting) const
{
    if (delayMs_ <= 0.0) {
        return waiting.arrivedMs;
    }
    return usualArrivalOf(waiting.index) + delayMs_;
}

}  // namespace videostream
