#ifndef AUDIOSTREAMCORE_H
#define AUDIOSTREAMCORE_H

#include <QByteArray>

#include <optional>

namespace audiostream {

/// Audio packet size in bytes (2-byte header + 768-byte payload)
constexpr int PacketSize = 770;

/// Header size in bytes (16-bit little-endian sequence number)
constexpr int HeaderSize = 2;

/// Payload size in bytes (192 stereo samples × 4 bytes)
constexpr int PayloadSize = 768;

/// Number of stereo samples per packet
constexpr int SamplesPerPacket = 192;

/// Bytes per stereo sample (L16 + R16)
constexpr int BytesPerSample = 4;

/// PAL C64 sample rate (Hz)
constexpr double PalSampleRate = 47982.8869047619;

/// NTSC C64 sample rate (Hz)
constexpr double NtscSampleRate = 47940.3408482143;

// ---------------------------------------------------------------------------
// Packet parsing
// ---------------------------------------------------------------------------

/**
 * @brief Result of parsing a valid audio packet.
 */
struct PacketParseResult
{
    quint16 sequenceNumber;  ///< 16-bit little-endian sequence number from header
    QByteArray samples;      ///< Raw audio payload (PayloadSize bytes)
};

/**
 * @brief Parses a raw UDP audio packet into its header and payload.
 *
 * @param packet Raw bytes received from the UDP socket.
 * @return PacketParseResult on success, or std::nullopt if the packet size
 *         is not exactly PacketSize (770) bytes.
 */
[[nodiscard]] std::optional<PacketParseResult> parsePacket(const QByteArray &packet);

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------

/**
 * @brief Returns the sample rate for a given video standard.
 * @param isNtsc True for NTSC, false for PAL.
 * @return NtscSampleRate if @p isNtsc is true, otherwise PalSampleRate.
 */
[[nodiscard]] double sampleRateForFormat(bool isNtsc);

}  // namespace audiostream

#endif  // AUDIOSTREAMCORE_H
