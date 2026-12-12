#ifndef AUDIOSTREAMRECEIVERSERVICE_H
#define AUDIOSTREAMRECEIVERSERVICE_H

#include "iaudiostreamreceiverservice.h"
#include "udpstreamsocket.h"

#include "core/audiopacketsequencer.h"
#include "core/audiostreamcore.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>

#include <functional>

/**
 * @brief UDP receiver for C64 Ultimate audio stream packets.
 *
 * This class manages UDP packet reception on the audio port (default 21001) and
 * passes the audio on as it arrives: in order, and with lost packets filled in.
 * It does not smooth the timing of arrivals; AudioPlaybackService does that.
 *
 * Audio packet format (770 bytes total):
 * - Header (2 bytes): sequence number (16-bit little-endian)
 * - Payload (768 bytes): 192 stereo samples (16-bit signed, little-endian)
 *
 * @par Example usage:
 * @code
 * AudioStreamReceiverService *receiver = new AudioStreamReceiverService(this);
 *
 * connect(receiver, &AudioStreamReceiverService::samplesReady,
 *         this, &MyClass::onAudioSamples);
 *
 * if (receiver->bind(21001)) {
 *     qDebug() << "Audio receiver started on port 21001";
 * }
 * @endcode
 */
class AudioStreamReceiverService : public IAudioStreamReceiverService
{
    Q_OBJECT

public:
    static constexpr quint16 DefaultPort = 21001;

    static constexpr int PacketSize = audiostream::PacketSize;
    static constexpr int HeaderSize = audiostream::HeaderSize;
    static constexpr int PayloadSize = audiostream::PayloadSize;
    static constexpr int SamplesPerPacket = audiostream::SamplesPerPacket;
    static constexpr int BytesPerSample = audiostream::BytesPerSample;

    explicit AudioStreamReceiverService(QObject *parent = nullptr);
    ~AudioStreamReceiverService() override;

    bool bind() override;
    bool bind(quint16 port);
    void close() override;
    [[nodiscard]] bool isActive() const override;

    [[nodiscard]] quint16 port() const;

    /**
     * @brief Callback interface for diagnostics timing data.
     */
    struct DiagnosticsCallback
    {
        std::function<void(qint64 arrivalTimeUs)> onPacketReceived;
        std::function<void(int gap)> onSampleDiscontinuity;
    };

    /**
     * @brief Sets the diagnostics callback.
     *
     * When set, these callbacks are invoked during packet processing
     * to provide high-frequency timing data for diagnostics.
     */
    void setDiagnosticsCallback(const DiagnosticsCallback &callback);

signals:
    void socketError(const QString &error);

    /**
     * @brief Emitted periodically with reception statistics.
     * @param packetsReceived Total packets received.
     * @param packetsLost Packets that never arrived.
     */
    void statsUpdated(quint64 packetsReceived, quint64 packetsLost);

private:
    void processPacket(const QByteArray &packet);

    UdpStreamSocket *streamSocket_ = nullptr;
    audiostream::PacketSequencer sequencer_;

    // Statistics
    quint64 totalPacketsReceived_ = 0;
    quint64 totalPacketsLost_ = 0;

    // Diagnostics
    DiagnosticsCallback diagnosticsCallback_;
    QElapsedTimer diagnosticsTimer_;
};

#endif  // AUDIOSTREAMRECEIVERSERVICE_H
