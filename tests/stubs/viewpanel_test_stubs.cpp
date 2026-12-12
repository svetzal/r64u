/**
 * @file viewpanel_test_stubs.cpp
 * @brief Link-time stubs for ViewPanel unit tests.
 *
 * ViewPanel includes StreamingService and VideoRecordingService headers.
 * These services have heavy dependency chains (Qt Multimedia, network sockets,
 * etc.).  The stubs here satisfy linker symbol requirements without pulling in
 * those chains.  All method bodies are no-ops or return safe defaults.
 *
 * StreamingDiagnosticsServiceService requires VideoStreamReceiverService and
 * AudioStreamReceiverService concrete types.  Since we include mock versions of those (from
 * MOCK_STREAMING), we only need to stub the StreamingDiagnosticsServiceService attachment hooks.
 */

#include "services/ierroremitter.h"
#include "services/streamingservice.h"
#include "services/videorecordingservice.h"

// ---------------------------------------------------------------------------
// StreamingService stubs
// ---------------------------------------------------------------------------

StreamingService::StreamingService(DeviceConnectionManager * /*connection*/,
                                   IStreamControlService * /*streamControl*/,
                                   IVideoStreamReceiverService * /*videoReceiver*/,
                                   IAudioStreamReceiverService * /*audioReceiver*/,
                                   IAudioPlaybackService * /*audioPlayback*/,
                                   KeyboardInputService * /*keyboardInput*/,
                                   INetworkInterfaceProvider * /*networkProvider*/, QObject *parent)
    : IErrorEmitter(parent)
{
}

StreamingService::~StreamingService() = default;

bool StreamingService::startStreaming()
{
    return false;
}

void StreamingService::stopStreaming() {}

void StreamingService::setPlaybackMode(playbackcore::Mode /*mode*/) {}

bool StreamingService::stopStreamingBeforeExit(std::chrono::milliseconds /*timeout*/)
{
    return true;
}

void StreamingService::onVideoFormatDetected(int /*format*/) {}

// ---------------------------------------------------------------------------
// VideoRecordingService stubs
// ---------------------------------------------------------------------------

VideoRecordingService::VideoRecordingService(QObject *parent) : IErrorEmitter(parent) {}

VideoRecordingService::~VideoRecordingService() = default;

void VideoRecordingService::connectToStreaming(StreamingService * /*manager*/) {}

bool VideoRecordingService::startRecording(const QString & /*filePath*/)
{
    return false;
}

bool VideoRecordingService::stopRecording()
{
    return false;
}

void VideoRecordingService::addFrame(const QImage & /*frame*/) {}

void VideoRecordingService::addAudioSamples(const QByteArray & /*samples*/, int /*sampleCount*/) {}

void VideoRecordingService::onRawFrameReady(const QByteArray & /*frameData*/,
                                            quint16 /*frameNumber*/,
                                            IVideoStreamReceiverService::VideoFormat /*format*/)
{
}

QString VideoRecordingService::prepareRecordingPath()
{
    return QString();
}

// ---------------------------------------------------------------------------
// Vic2 frame converter stub (used by VideoDisplayWidget)
// ---------------------------------------------------------------------------

#include "services/vic2frameconverter.h"

/// Makes a picture of one colour, whose blue part is the first byte of the frame.
QImage Vic2::convertFrame(const QByteArray &frameData,
                          IVideoStreamReceiverService::VideoFormat format)
{
    QImage image(384, format == IVideoStreamReceiverService::VideoFormat::NTSC ? 240 : 272,
                 QImage::Format_RGB32);
    image.fill(qRgb(0, 0, frameData.isEmpty() ? 0 : static_cast<uchar>(frameData.front())));
    return image;
}

// ---------------------------------------------------------------------------
// StreamingDiagnosticsService stubs
// ---------------------------------------------------------------------------

#include "services/streamingdiagnosticsservice.h"

StreamingDiagnosticsService::StreamingDiagnosticsService(QObject *parent) : QObject(parent) {}

StreamingDiagnosticsService::~StreamingDiagnosticsService() = default;

void StreamingDiagnosticsService::reset() {}

void StreamingDiagnosticsService::setVideoPlayoutSource(
    std::function<videostream::FramePlayout::Stats()> /*source*/)
{
}

void StreamingDiagnosticsService::attachVideoReceiver(VideoStreamReceiverService * /*receiver*/) {}

void StreamingDiagnosticsService::attachAudioReceiver(AudioStreamReceiverService * /*receiver*/) {}

QString StreamingDiagnosticsService::qualityLevelString(QualityLevel /*level*/)
{
    return QString();
}

QColor StreamingDiagnosticsService::qualityLevelColor(QualityLevel /*level*/)
{
    return QColor();
}

void StreamingDiagnosticsService::onUpdateTimer() {}

void StreamingDiagnosticsService::onVideoStatsUpdated(quint64 /*bytesReceived*/,
                                                      quint64 /*packetsReceived*/,
                                                      quint64 /*packetsLost*/)
{
}

void StreamingDiagnosticsService::onAudioStatsUpdated(quint64 /*packetsReceived*/,
                                                      quint64 /*packetsLost*/)
{
}

// ---------------------------------------------------------------------------
// StreamingService::createDefault stub
// ---------------------------------------------------------------------------

#include "services/deviceconnectionmanager.h"

StreamingService *StreamingService::createDefault(DeviceConnectionManager *connection,
                                                  QObject *parent)
{
    return new StreamingService(connection, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                parent);
}
