/**
 * @file streamingservice.cpp
 * @brief Implementation of the StreamingService service.
 */

#include "streamingservice.h"

#include "audioplaybackservice.h"
#include "audiostreamreceiverservice.h"
#include "deviceconnectionmanager.h"
#include "iaudioplaybackservice.h"
#include "iaudiostreamreceiverservice.h"
#include "inetworkinterfaceprovider.h"
#include "irestclient.h"
#include "istreamcontrolservice.h"
#include "ivideostreamreceiverservice.h"
#include "keyboardinputservice.h"
#include "networkinterfaceprovider.h"
#include "streamcontrolservice.h"
#include "streamingdiagnosticsservice.h"
#include "videostreamreceiverservice.h"

#include "core/audiostreamcore.h"
#include "core/streamadvicecore.h"
#include "utils/logging.h"

#include <QEventLoop>
#include <QHostAddress>
#include <QTimer>
#include <QUrl>

StreamingService::StreamingService(DeviceConnectionManager *connection,
                                   IStreamControlService *streamControl,
                                   IVideoStreamReceiverService *videoReceiver,
                                   IAudioStreamReceiverService *audioReceiver,
                                   IAudioPlaybackService *audioPlayback,
                                   KeyboardInputService *keyboardInput,
                                   INetworkInterfaceProvider *networkProvider, QObject *parent)
    : IErrorEmitter(parent), deviceConnection_(connection), streamControl_(streamControl),
      videoReceiver_(videoReceiver), audioReceiver_(audioReceiver), audioPlayback_(audioPlayback),
      keyboardInput_(keyboardInput), networkProvider_(networkProvider),
      concreteVideoReceiver_(qobject_cast<VideoStreamReceiverService *>(videoReceiver)),
      concreteAudioReceiver_(qobject_cast<AudioStreamReceiverService *>(audioReceiver)),
      videoWaitTimer_(new QTimer(this))
{
    Q_ASSERT(deviceConnection_ && "DeviceConnectionManager is required");

    videoWaitTimer_->setSingleShot(true);
    videoWaitTimer_->setInterval(DefaultVideoWaitTimeout);
    connect(videoWaitTimer_, &QTimer::timeout, this, &StreamingService::onVideoWaitExpired);

    // Connect video receiver format detection
    connect(videoReceiver_, &IVideoStreamReceiverService::formatDetected, this,
            [this](IVideoStreamReceiverService::VideoFormat format) {
                onVideoFormatDetected(static_cast<int>(format));
            });

    // Either signal proves that video is getting through
    connect(videoReceiver_, &IVideoStreamReceiverService::formatDetected, this,
            &StreamingService::onVideoArrived);
    connect(videoReceiver_, &IVideoStreamReceiverService::frameReady, this,
            &StreamingService::onVideoArrived);

    // Connect audio receiver to playback
    connect(audioReceiver_, &IAudioStreamReceiverService::samplesReady, audioPlayback_,
            &IAudioPlaybackService::writeSamples);

    // Connect stream control signals
    connect(streamControl_, &IStreamControlService::started, this,
            &StreamingService::onStreamsAccepted);
    connect(streamControl_, &IStreamControlService::startFailed, this,
            &StreamingService::onStartFailed);

    if (keyboardInput_) {
        connect(deviceConnection_, &DeviceConnectionManager::stateChanged, keyboardInput_,
                [keyboard = keyboardInput_](DeviceConnectionManager::ConnectionState state) {
                    if (state == DeviceConnectionManager::ConnectionState::Connected) {
                        keyboard->beginConnection();
                    } else {
                        keyboard->endConnection();
                    }
                });
    }
}

StreamingService *StreamingService::createDefault(DeviceConnectionManager *connection,
                                                  QObject *parent)
{
    // Create owned streaming services (parented to manager)
    IRestClient *restClient = connection ? connection->restClient() : nullptr;
    auto *streamControl = new StreamControlService(restClient, nullptr);
    auto *videoReceiver = new VideoStreamReceiverService(nullptr);
    auto *audioReceiver = new AudioStreamReceiverService(nullptr);
    auto *audioPlayback = new AudioPlaybackService(nullptr);
    auto *keyboardInput = new KeyboardInputService(restClient, nullptr);
    auto *networkProvider = new NetworkInterfaceProvider();

    auto *manager = new StreamingService(connection, streamControl, videoReceiver, audioReceiver,
                                         audioPlayback, keyboardInput, networkProvider, parent);

    // Transfer ownership of all services to the manager
    streamControl->setParent(manager);
    videoReceiver->setParent(manager);
    audioReceiver->setParent(manager);
    audioPlayback->setParent(manager);
    keyboardInput->setParent(manager);

    // Attach diagnostics to receivers (diagnostics also owned by manager)
    auto *diagnostics = new StreamingDiagnosticsService(manager);
    manager->diagnostics_ = diagnostics;
    diagnostics->attachVideoReceiver(videoReceiver);
    diagnostics->attachAudioReceiver(audioReceiver);

    // Set up diagnostics callbacks
    auto videoCallback = diagnostics->videoCallback();
    videoReceiver->setDiagnosticsCallback(
        {videoCallback.onPacketReceived, videoCallback.onFrameStarted,
         videoCallback.onFrameCompleted, videoCallback.onOutOfOrderPacket});

    auto audioCallback = diagnostics->audioCallback();
    audioReceiver->setDiagnosticsCallback(
        {audioCallback.onPacketReceived, audioCallback.onSampleDiscontinuity});
    diagnostics->setAudioPlayoutSource([audioPlayback]() { return audioPlayback->stats(); });

    return manager;
}

StreamingService::~StreamingService()
{
    // Tell the device to stop and release local resources, but notify no one:
    // observers such as the owning ViewPanel may be part-way through their own
    // destruction when this runs.
    if (isStreaming_) {
        releaseStreamingResources();
    }
    delete networkProvider_;
}

bool StreamingService::startStreaming()
{
    if (isStreaming_) {
        const QString msg = tr("Already streaming");
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    if (!deviceConnection_ || !deviceConnection_->isConnected()) {
        const QString msg = tr("Not connected to device");
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    if (!deviceConnection_->restClient()) {
        const QString msg = tr("REST client not available");
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    if (!streamControl_) {
        const QString msg = tr("Stream control client not available");
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    // Extract device host from REST client URL
    QString deviceUrl = deviceConnection_->restClient()->host();
    LOG_VERBOSE() << "StreamingService::startStreaming: deviceUrl from restClient:" << deviceUrl;
    QString deviceHost = QUrl(deviceUrl).host();
    if (deviceHost.isEmpty()) {
        deviceHost = deviceUrl;
    }
    LOG_VERBOSE() << "StreamingService::startStreaming: extracted deviceHost:" << deviceHost;

    // Find local IP that can reach the device
    QString targetHost = findLocalHostForDevice();
    if (targetHost.isEmpty()) {
        const QString msg = tr("Could not determine local IP address for streaming.\n\n"
                               "Device IP: %1\n"
                               "Make sure you're on the same network as the C64 device.")
                                .arg(deviceHost);
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    LOG_VERBOSE() << "StreamingService::startStreaming: Local IP for streaming:" << targetHost;

    return openStreams(targetHost);
}

bool StreamingService::openStreams(const QString &targetHost)
{
    // Start UDP receivers
    if (!videoReceiver_->bind()) {
        const QString msg = tr("Failed to bind video receiver port.");
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    if (!audioReceiver_->bind()) {
        videoReceiver_->close();
        const QString msg = tr("Failed to bind audio receiver port.");
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    // Start audio playback
    if (!audioPlayback_->start()) {
        videoReceiver_->close();
        audioReceiver_->close();
        const QString msg = tr("Failed to start audio playback.");
        emit errorReported(ErrorCategory::System, ErrorSeverity::Warning, tr("Streaming Error"),
                           msg);
        return false;
    }

    // Ask the device for the streams; it answers later
    LOG_VERBOSE() << "StreamingService::openStreams: Requesting streams to" << targetHost
                  << "video port:" << VideoStreamReceiverService::DefaultPort
                  << "audio port:" << AudioStreamReceiverService::DefaultPort;
    streamControl_->startAllStreams(targetHost, VideoStreamReceiverService::DefaultPort,
                                    AudioStreamReceiverService::DefaultPort);

    isStreaming_ = true;
    videoArrived_ = false;
    currentTargetHost_ = targetHost;

    // Enable diagnostics collection
    if (diagnostics_) {
        diagnostics_->setEnabled(true);
    }

    emit streamingStarted(targetHost);

    return true;
}

void StreamingService::stopStreaming()
{
    if (!isStreaming_) {
        qCWarning(LogStreaming) << "stopStreaming called but not currently streaming";
        return;
    }

    releaseStreamingResources();
    emit streamingStopped();
}

bool StreamingService::stopStreamingBeforeExit(std::chrono::milliseconds timeout)
{
    if (isStreaming_) {
        stopStreaming();
    }
    if (keyboardInput_) {
        keyboardInput_->releaseAll();
    }
    const auto isSettled = [this]() {
        return (!streamControl_ || streamControl_->isIdle()) &&
               (!keyboardInput_ || keyboardInput_->isIdle());
    };
    if (isSettled()) {
        return true;
    }

    QEventLoop untilSettled;
    const auto quitIfSettled = [&untilSettled, isSettled]() {
        if (isSettled()) {
            untilSettled.quit();
        }
    };
    if (streamControl_) {
        connect(streamControl_, &IStreamControlService::idle, &untilSettled, quitIfSettled);
    }
    if (keyboardInput_) {
        connect(keyboardInput_, &KeyboardInputService::idle, &untilSettled, quitIfSettled);
    }
    QTimer::singleShot(timeout, &untilSettled, &QEventLoop::quit);
    untilSettled.exec(QEventLoop::ExcludeUserInputEvents);

    const bool settled = isSettled();
    if (!settled) {
        qCWarning(LogStreaming) << "Stream stops or key releases still unanswered after"
                                << timeout.count() << "ms; exiting anyway";
    }
    return settled;
}

void StreamingService::setVideoWaitTimeout(std::chrono::milliseconds timeout)
{
    videoWaitTimer_->setInterval(timeout);
}

void StreamingService::setPlaybackMode(playbackcore::Mode mode)
{
    audioPlayback_->setPlaybackMode(mode);
}

void StreamingService::onStreamsAccepted()
{
    // Counted from here because the device may take seconds to answer, and a
    // refusal is reported on its own. Video can even overtake the answer.
    if (isStreaming_ && !videoArrived_) {
        videoWaitTimer_->start();
    }
}

void StreamingService::onVideoArrived()
{
    videoArrived_ = true;
    videoWaitTimer_->stop();
}

void StreamingService::onStartFailed(const QString &deviceError)
{
    giveUp(streamadvicecore::explainStartFailure(deviceError));
}

void StreamingService::onVideoWaitExpired()
{
    giveUp(streamadvicecore::explainMissingVideo(VideoStreamReceiverService::DefaultPort));
}

void StreamingService::giveUp(const QString &explanation)
{
    stopStreaming();
    emit streamUnavailable(explanation);
    emit errorReported(ErrorCategory::Connection, ErrorSeverity::Warning, tr("Streaming Error"),
                       explanation);
}

void StreamingService::releaseStreamingResources()
{
    videoWaitTimer_->stop();
    streamControl_->stopAllStreams();
    if (keyboardInput_) {
        // Without a picture nobody sees a key that is still held
        keyboardInput_->releaseAll();
    }

    // Disable diagnostics collection
    if (diagnostics_) {
        diagnostics_->setEnabled(false);
    }

    // Stop receivers and playback
    audioPlayback_->stop();
    videoReceiver_->close();
    audioReceiver_->close();

    isStreaming_ = false;
    currentTargetHost_.clear();
}

void StreamingService::onVideoFormatDetected(int format)
{
    auto videoFormat = static_cast<IVideoStreamReceiverService::VideoFormat>(format);
    switch (videoFormat) {
    case IVideoStreamReceiverService::VideoFormat::PAL:
        audioPlayback_->setSourceRate(audiostream::PalSampleRate);
        break;
    case IVideoStreamReceiverService::VideoFormat::NTSC:
        audioPlayback_->setSourceRate(audiostream::NtscSampleRate);
        break;
    default:
        break;
    }

    emit videoFormatDetected(format);
}

QString StreamingService::findLocalHostForDevice() const
{
    if (!deviceConnection_ || !deviceConnection_->restClient()) {
        return {};
    }

    QString deviceUrl = deviceConnection_->restClient()->host();
    QString deviceHost = QUrl(deviceUrl).host();
    if (deviceHost.isEmpty()) {
        deviceHost = deviceUrl;
    }

    QHostAddress deviceAddr(deviceHost);
    if (deviceAddr.isNull() || deviceAddr.protocol() != QAbstractSocket::IPv4Protocol) {
        LOG_VERBOSE() << "StreamingService::findLocalHostForDevice: Invalid device IP - isNull:"
                      << deviceAddr.isNull() << "protocol:" << deviceAddr.protocol();
        return {};
    }
    LOG_VERBOSE() << "StreamingService::findLocalHostForDevice: device IP address:"
                  << deviceAddr.toString();

    QString targetHost;

    for (const QNetworkInterface &iface : networkProvider_->allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) ||
            !(iface.flags() & QNetworkInterface::IsRunning) ||
            (iface.flags() & QNetworkInterface::IsLoopBack)) {
            continue;
        }

        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol) {
                continue;
            }

            QHostAddress subnet = entry.netmask();
            if ((entry.ip().toIPv4Address() & subnet.toIPv4Address()) ==
                (deviceAddr.toIPv4Address() & subnet.toIPv4Address())) {
                targetHost = entry.ip().toString();
                break;
            }
        }
        if (!targetHost.isEmpty()) {
            break;
        }
    }

    if (targetHost.isEmpty()) {
        LOG_VERBOSE() << "StreamingService::findLocalHostForDevice: Could not find local IP on "
                         "same subnet as device";
    }

    return targetHost;
}
