/**
 * @file audioplaybackservice.cpp
 * @brief Implementation of the audio playback service.
 */

#include "audioplaybackservice.h"

#include "utils/logging.h"

#include <QAudioDevice>
#include <QMediaDevices>

namespace {

/// Size to request for the sink's own buffer: enough for the mode that queues the most.
constexpr int SinkCapacityMs = playbackcore::timing(playbackcore::Mode::Smooth).sinkBufferMs;

/**
 * @brief Presents a PlayoutBuffer to QAudioSink as an endless source of audio.
 *
 * The buffer delivers silence when it has no audio. The sink therefore keeps running,
 * and the fades around an interruption stay under control of the buffer.
 *
 * The sink fills its own buffer with all that is available. This device only offers
 * what the sink should have queued, so the delay can change without restarting the
 * sink. It is fine to offer nothing: the sink asks again after each 10 ms or so of output.
 */
class PlayoutDevice : public QIODevice
{
public:
    PlayoutDevice(audiostream::PlayoutBuffer &buffer, std::function<qint64()> demand)
        : buffer_(buffer), demand_(std::move(demand))
    {
        // Unbuffered, or QIODevice itself would read ahead and add delay
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }

    [[nodiscard]] bool isSequential() const override { return true; }
    [[nodiscard]] qint64 bytesAvailable() const override { return demand_(); }

protected:
    qint64 readData(char *data, qint64 maxSize) override { return buffer_.read(data, maxSize); }
    qint64 writeData(const char * /*data*/, qint64 /*maxSize*/) override { return -1; }

private:
    audiostream::PlayoutBuffer &buffer_;
    std::function<qint64()> demand_;
};

}  // namespace

AudioPlaybackService::AudioPlaybackService(QObject *parent)
    : IAudioPlaybackService(parent),
      playoutDevice_(std::make_unique<PlayoutDevice>(playout_, [this]() { return sinkDemand(); }))
{
}

AudioPlaybackService::~AudioPlaybackService()
{
    // Release the sink but notify no one: observers may be part-way through
    // their own destruction when this runs. Stopping the sink reports its state
    // change back to onStateChanged(), so detach from it first.
    if (audioSink_) {
        audioSink_->disconnect(this);
    }
    releaseSink();
}

bool AudioPlaybackService::start()
{
    if (isPlaying_) {
        return true;
    }

    playout_.reset();
    playout_.setReserve(timing_.reserveMs, timing_.maxReserveMs);
    sinkUnderruns_ = 0;

    const QString failure = openSink();
    if (!failure.isEmpty()) {
        releaseSink();
        qCWarning(LogStreaming) << "AudioPlaybackService:" << failure;
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           failure);
        return false;
    }

    isPlaying_ = true;
    emit playbackStateChanged(true);
    return true;
}

void AudioPlaybackService::stop()
{
    if (!isPlaying_) {
        return;
    }

    releaseSink();
    emit playbackStateChanged(false);
}

void AudioPlaybackService::releaseSink()
{
    if (audioSink_) {
        audioSink_->stop();
        audioSink_.reset();
    }
    isPlaying_ = false;
}

void AudioPlaybackService::setSourceRate(double hz)
{
    playout_.setSourceRate(hz);
}

void AudioPlaybackService::setPlaybackMode(playbackcore::Mode mode)
{
    timing_ = playbackcore::timing(mode);
}

qint64 AudioPlaybackService::sinkDemand()
{
    if (!audioSink_) {
        return 0;
    }

    const qint64 capacity = audioSink_->bufferSize();
    const qint64 free = audioSink_->bytesFree();
    if (playout_.isPlaying() && free >= capacity) {
        // The playout buffer never runs dry, so this thread was too busy to serve the
        // sink. Its idle state does not tell: that needs 10 ms without any sound.
        ++sinkUnderruns_;
    }
    const qint64 demand = playbackcore::bytesToQueue(
        capacity, free, audioSink_->format().bytesForDuration(timing_.sinkBufferMs * 1000LL));
    if (demand > 0) {
        // Not before the sink has used up what another mode left queued, because the
        // reserve grows while the sink takes nothing
        playout_.setReserve(timing_.reserveMs, timing_.maxReserveMs);
    }
    return demand;
}

void AudioPlaybackService::setVolume(qreal volume)
{
    volume_ = qBound(0.0, volume, 1.0);
    if (audioSink_) {
        audioSink_->setVolume(volume_);
    }
}

qreal AudioPlaybackService::volume() const
{
    if (audioSink_) {
        return audioSink_->volume();
    }
    return volume_;
}

audiostream::PlayoutBuffer::Stats AudioPlaybackService::stats() const
{
    auto stats = playout_.stats();
    stats.underruns += sinkUnderruns_;
    return stats;
}

void AudioPlaybackService::writeSamples(const QByteArray &samples, int /*sampleCount*/)
{
    if (!isPlaying_) {
        qCDebug(LogStreaming) << "writeSamples dropped: not playing";
        return;
    }
    playout_.write(samples);
}

void AudioPlaybackService::onStateChanged(QAudio::State state)
{
    if (state == QAudio::StoppedState && isPlaying_ && audioSink_ &&
        audioSink_->error() != QAudio::NoError) {
        const QString msg = QString("Audio error: %1").arg(audioSink_->error());
        qCWarning(LogStreaming) << "AudioPlaybackService:" << msg;
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
    }
}

std::optional<QAudioFormat>
AudioPlaybackService::chooseFormat(int preferredRate,
                                   const std::function<bool(const QAudioFormat &)> &isSupported)
{
    for (const int channels : {2, 1}) {
        for (const int rate : {DefaultSampleRate, preferredRate}) {
            QAudioFormat format;
            format.setSampleFormat(QAudioFormat::Int16);
            format.setChannelCount(channels);
            format.setSampleRate(rate);
            if (format.isValid() && isSupported(format)) {
                return format;
            }
        }
    }
    return std::nullopt;
}

QString AudioPlaybackService::openSink()
{
    const QAudioDevice output = QMediaDevices::defaultAudioOutput();
    if (output.isNull()) {
        return tr("No audio output device available");
    }

    const auto format = chooseFormat(
        output.preferredFormat().sampleRate(),
        [&output](const QAudioFormat &candidate) { return output.isFormatSupported(candidate); });
    if (!format) {
        return tr("The audio output %1 does not support 16-bit audio").arg(output.description());
    }
    playout_.setSinkFormat(format->sampleRate(), format->channelCount());

    audioSink_ = std::make_unique<QAudioSink>(output, *format);
    audioSink_->setVolume(volume_);
    audioSink_->setBufferSize(format->bytesForDuration(SinkCapacityMs * 1000LL));
    connect(audioSink_.get(), &QAudioSink::stateChanged, this,
            &AudioPlaybackService::onStateChanged);

    audioSink_->start(playoutDevice_.get());
    if (audioSink_->error() != QAudio::NoError || audioSink_->state() == QAudio::StoppedState) {
        return tr("Failed to start audio output: error code %1").arg(audioSink_->error());
    }
    qCDebug(LogStreaming) << "Audio output" << *format << "with a buffer of"
                          << format->durationForBytes(audioSink_->bufferSize()) / 1000 << "ms";
    return {};
}
