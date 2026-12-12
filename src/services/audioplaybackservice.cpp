/**
 * @file audioplaybackservice.cpp
 * @brief Implementation of the audio playback service.
 */

#include "audioplaybackservice.h"

#include "utils/logging.h"

#include <QAudioDevice>
#include <QMediaDevices>

namespace {

/**
 * @brief Presents a PlayoutBuffer to QAudioSink as an endless source of audio.
 *
 * The sink asks again only while a device has data to give, so this one always has:
 * the buffer delivers silence when it has no audio. The sink therefore keeps
 * running, and the fades around an interruption stay under control of the buffer.
 */
class PlayoutDevice : public QIODevice
{
public:
    explicit PlayoutDevice(audiostream::PlayoutBuffer &buffer) : buffer_(buffer)
    {
        // Unbuffered, or QIODevice itself would read ahead and add delay
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }

    [[nodiscard]] bool isSequential() const override { return true; }
    [[nodiscard]] qint64 bytesAvailable() const override { return PlentyOfBytes; }

protected:
    qint64 readData(char *data, qint64 maxSize) override { return buffer_.read(data, maxSize); }
    qint64 writeData(const char * /*data*/, qint64 /*maxSize*/) override { return -1; }

private:
    static constexpr qint64 PlentyOfBytes = 1024LL * 1024;

    audiostream::PlayoutBuffer &buffer_;
};

}  // namespace

AudioPlaybackService::AudioPlaybackService(QObject *parent)
    : IAudioPlaybackService(parent), playoutDevice_(std::make_unique<PlayoutDevice>(playout_))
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
    switch (state) {
    case QAudio::IdleState:
        // The playout buffer never runs dry, so this thread was too busy to serve the sink
        if (playout_.isPlaying()) {
            ++sinkUnderruns_;
        }
        break;
    case QAudio::StoppedState:
        if (isPlaying_ && audioSink_ && audioSink_->error() != QAudio::NoError) {
            const QString msg = QString("Audio error: %1").arg(audioSink_->error());
            qCWarning(LogStreaming) << "AudioPlaybackService:" << msg;
            emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                               msg);
        }
        break;
    default:
        break;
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
    audioSink_->setBufferSize(format->bytesForDuration(SinkBufferMs * 1000LL));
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
