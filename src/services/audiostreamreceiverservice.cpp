/**
 * @file audiostreamreceiverservice.cpp
 * @brief Implementation of the UDP audio stream receiver.
 */

#include "audiostreamreceiverservice.h"

AudioStreamReceiverService::AudioStreamReceiverService(QObject *parent)
    : IAudioStreamReceiverService(parent),
      streamSocket_(new UdpStreamSocket(1024 * 1024, PacketSize, this))
{
    connect(streamSocket_, &UdpStreamSocket::packetReceived, this,
            &AudioStreamReceiverService::processPacket);
    connect(streamSocket_, &UdpStreamSocket::socketError, this,
            &AudioStreamReceiverService::socketError);
}

AudioStreamReceiverService::~AudioStreamReceiverService()
{
    close();
}

bool AudioStreamReceiverService::bind()
{
    return bind(DefaultPort);
}

bool AudioStreamReceiverService::bind(quint16 port)
{
    sequencer_.reset();
    totalPacketsReceived_ = 0;
    totalPacketsLost_ = 0;

    return streamSocket_->bind(port);
}

void AudioStreamReceiverService::close()
{
    streamSocket_->close();
}

bool AudioStreamReceiverService::isActive() const
{
    return streamSocket_->isActive();
}

quint16 AudioStreamReceiverService::port() const
{
    return streamSocket_->port();
}

void AudioStreamReceiverService::setDiagnosticsCallback(const DiagnosticsCallback &callback)
{
    diagnosticsCallback_ = callback;
    if (callback.onPacketReceived || callback.onSampleDiscontinuity) {
        diagnosticsTimer_.start();
    }
}

void AudioStreamReceiverService::processPacket(const QByteArray &packet)
{
    totalPacketsReceived_++;

    if (diagnosticsCallback_.onPacketReceived && diagnosticsTimer_.isValid()) {
        diagnosticsCallback_.onPacketReceived(diagnosticsTimer_.nsecsElapsed() / 1000);
    }

    const auto parsed = audiostream::parsePacket(packet);
    if (!parsed) {
        return;  // Malformed packet (wrong size)
    }

    const auto output = sequencer_.push(parsed->sequenceNumber, parsed->samples);
    if (output.packetsLost > 0) {
        totalPacketsLost_ += static_cast<quint64>(output.packetsLost);
        if (diagnosticsCallback_.onSampleDiscontinuity) {
            diagnosticsCallback_.onSampleDiscontinuity(output.packetsLost);
        }
    }
    if (!output.samples.isEmpty()) {
        emit samplesReady(output.samples, static_cast<int>(output.samples.size() / BytesPerSample));
    }

    // Emit stats periodically
    if (totalPacketsReceived_ % 250 == 0) {
        emit statsUpdated(totalPacketsReceived_, totalPacketsLost_);
    }
}
