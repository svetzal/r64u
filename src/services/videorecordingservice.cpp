/**
 * @file videorecordingservice.cpp
 * @brief Implementation of video recording to AVI files.
 */

#include "videorecordingservice.h"

#include "audiostreamreceiverservice.h"
#include "streamingservice.h"
#include "vic2frameconverter.h"
#include "videostreamreceiverservice.h"

#include "core/audiostreamcore.h"
#include "utils/logging.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QMutexLocker>
#include <QSettings>
#include <QStandardPaths>

#include <cmath>

VideoRecordingService::VideoRecordingService(QObject *parent) : IErrorEmitter(parent) {}

QString VideoRecordingService::prepareRecordingPath()
{
    QSettings settings;
    QString captureDir =
        settings
            .value("capture/directory",
                   QStandardPaths::writableLocation(QStandardPaths::MoviesLocation))
            .toString();

    QDir dir(captureDir);
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    return dir.filePath(QString("r64u_recording_%1.avi").arg(timestamp));
}

void VideoRecordingService::connectToStreaming(StreamingService *manager)
{
    if (manager && manager->videoReceiver()) {
        connect(manager->videoReceiver(), &VideoStreamReceiverService::frameReady, this,
                &VideoRecordingService::onRawFrameReady);
    }
    if (manager && manager->audioReceiver()) {
        connect(manager->audioReceiver(), &AudioStreamReceiverService::samplesReady, this,
                &VideoRecordingService::addAudioSamples);
    }
}

void VideoRecordingService::onRawFrameReady(const QByteArray &frameData, quint16 frameNumber,
                                            IVideoStreamReceiverService::VideoFormat format)
{
    Q_UNUSED(frameNumber)
    if (!recording_) {
        return;
    }
    if (format != IVideoStreamReceiverService::VideoFormat::Unknown) {
        const bool isNtsc = format == IVideoStreamReceiverService::VideoFormat::NTSC;
        audioSampleRate_ = static_cast<int>(std::lround(audiostream::sampleRateForFormat(isNtsc)));
    }
    addFrame(Vic2::convertFrame(frameData, format));
}

VideoRecordingService::~VideoRecordingService()
{
    // Finalize the file but notify no one: observers such as the owning
    // ViewPanel may be part-way through their own destruction when this runs.
    QMutexLocker locker(&mutex_);
    if (recording_) {
        finishRecording();
    }
}

bool VideoRecordingService::startRecording(const QString &filePath)
{
    QMutexLocker locker(&mutex_);

    if (recording_) {
        const QString msg = tr("Already recording");
        emit error(msg);
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    file_.setFileName(filePath);
    if (!file_.open(QIODevice::WriteOnly)) {
        const QString msg = tr("Failed to open file for writing: %1").arg(file_.errorString());
        emit error(msg);
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    recordingPath_ = filePath;
    frameCount_ = 0;
    width_ = 0;
    height_ = 0;
    startTime_ = QDateTime::currentDateTime();
    lastFrameTime_ = startTime_;
    chunkIndex_.clear();
    audioSampleCount_ = 0;
    audioSampleRate_ = avi::AudioSampleRate;

    // Write placeholder AVI header (will be updated when finalizing)
    writeAviHeader();

    recording_ = true;
    emit recordingStarted(filePath);
    return true;
}

bool VideoRecordingService::stopRecording()
{
    QMutexLocker locker(&mutex_);

    if (!recording_) {
        qCWarning(LogRecording) << "stopRecording called but not currently recording";
        return false;
    }

    const int count = frameCount_;
    const QString path = finishRecording();

    emit recordingStopped(path, count);
    return true;
}

QString VideoRecordingService::finishRecording()
{
    recording_ = false;

    // Finalize the AVI file
    finalizeAvi();
    file_.close();

    QString path = recordingPath_;
    recordingPath_.clear();
    return path;
}

void VideoRecordingService::addFrame(const QImage &frame)
{
    QMutexLocker locker(&mutex_);

    if (!recording_ || frame.isNull()) {
        qCDebug(LogRecording) << "addFrame skipped: not recording or null frame";
        return;
    }

    // Store dimensions from first frame
    if (frameCount_ == 0) {
        width_ = frame.width();
        height_ = frame.height();
    }

    // Record frame timing
    lastFrameTime_ = QDateTime::currentDateTime();

    // Convert frame to JPEG
    QByteArray jpegData;
    QBuffer buffer(&jpegData);
    buffer.open(QIODevice::WriteOnly);

    // Use RGB32 format for consistent encoding
    QImage rgbFrame = frame;
    if (frame.format() != QImage::Format_RGB32) {
        rgbFrame = frame.convertToFormat(QImage::Format_RGB32);
    }

    if (!rgbFrame.save(&buffer, "JPEG", 85)) {
        qCWarning(LogRecording) << "VideoRecordingService: JPEG encoding failed, frame dropped";
        const QString msg = tr("Frame encoding failed");
        emit error(msg);
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return;
    }

    // Pad to even size (AVI requirement)
    jpegData = avi::padToEven(jpegData);

    // Record chunk info for index
    ChunkInfo info;
    info.fourCC = "00dc";
    info.offset = file_.pos() - moviListStart_;
    info.size = jpegData.size();
    chunkIndex_.append(info);

    // Write video frame chunk
    writeChunk("00dc", jpegData);
    frameCount_++;
}

void VideoRecordingService::addAudioSamples(const QByteArray &samples, int sampleCount)
{
    QMutexLocker locker(&mutex_);

    if (!recording_ || samples.isEmpty()) {
        qCDebug(LogRecording) << "addAudioSamples skipped: not recording or empty samples";
        return;
    }

    // Pad to even size (AVI requirement)
    QByteArray audioData = avi::padToEven(samples);

    // Record chunk info for index
    ChunkInfo info;
    info.fourCC = "01wb";
    info.offset = file_.pos() - moviListStart_;
    info.size = audioData.size();
    chunkIndex_.append(info);

    // Write audio chunk
    writeChunk("01wb", audioData);
    audioSampleCount_ += sampleCount;
}

void VideoRecordingService::writeChunk(const QByteArray &fourCC, const QByteArray &data)
{
    file_.write(avi::buildChunk(fourCC, data));
}

void VideoRecordingService::writeAviHeader()
{
    QByteArray initialHeader = avi::buildInitialHeader();
    file_.write(initialHeader);

    // The initial header ends with: ... LIST [size:4] movi
    // moviListSizePos_ points to the 4-byte size field before "movi"
    moviListSizePos_ = static_cast<qint64>(initialHeader.size()) - 8;
    moviListStart_ = file_.pos();  // Position right after "movi"
}

void VideoRecordingService::finalizeAvi()
{
    if (frameCount_ == 0) {
        return;
    }

    // Capture movi LIST size before writing the index
    qint64 moviEnd = file_.pos();
    qint64 moviSize = moviEnd - moviListSizePos_ - 4;

    // Write idx1 chunk using pure core function
    writeChunk("idx1", avi::buildIdx1(chunkIndex_));

    // Compute RIFF file size
    qint64 fileEnd = file_.pos();
    qint64 riffSize = fileEnd - 8;

    // Calculate actual frame rate
    qint64 durationMs = startTime_.msecsTo(lastFrameTime_);
    double fps = avi::calculateFps(frameCount_, durationMs);

    // Build and write the finalised header at offset 0
    avi::StreamParams params;
    params.width = width_;
    params.height = height_;
    params.frameCount = frameCount_;
    params.fps = fps;
    params.audioSampleCount = audioSampleCount_;
    params.audioSampleRate = audioSampleRate_;

    QByteArray finalHeader = avi::buildFinalizedHeader(params);
    file_.seek(0);
    file_.write(finalHeader);

    // Patch RIFF file size at offset 4 (overrides the placeholder)
    file_.seek(4);
    file_.write(avi::writeLittleEndian32(static_cast<quint32>(riffSize)));

    // Patch movi LIST size (overrides the placeholder written into finalHeader)
    file_.seek(moviListSizePos_);
    file_.write(avi::writeLittleEndian32(static_cast<quint32>(moviSize)));
}
