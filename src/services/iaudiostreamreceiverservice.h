#ifndef IAUDIOSTREAMRECEIVERSERVICE_H
#define IAUDIOSTREAMRECEIVERSERVICE_H

#include <QByteArray>
#include <QObject>

/**
 * @brief Abstract interface for receiving C64 Ultimate audio stream packets.
 */
class IAudioStreamReceiverService : public QObject
{
    Q_OBJECT

public:
    explicit IAudioStreamReceiverService(QObject *parent = nullptr) : QObject(parent) {}
    ~IAudioStreamReceiverService() override = default;

    /**
     * @brief Binds the UDP socket to the default audio port.
     * @return true if binding succeeded, false otherwise.
     */
    virtual bool bind() = 0;

    /**
     * @brief Closes the UDP socket and stops reception.
     */
    virtual void close() = 0;

    /**
     * @brief Returns whether the socket is bound and receiving.
     * @return true if active, false otherwise.
     */
    [[nodiscard]] virtual bool isActive() const = 0;

signals:
    /**
     * @brief Emitted as audio arrives.
     *
     * The audio is continuous and in order, at the sample rate of the C64. Its
     * timing is that of the network: pauses are followed by bursts.
     *
     * @param samples Interleaved stereo samples (16-bit signed, little-endian).
     * @param sampleCount Number of stereo sample pairs.
     */
    void samplesReady(const QByteArray &samples, int sampleCount);
};

#endif  // IAUDIOSTREAMRECEIVERSERVICE_H
