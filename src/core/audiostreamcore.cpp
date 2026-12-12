/**
 * @file audiostreamcore.cpp
 * @brief Implementation of pure audio stream packet parsing and rate calculation functions.
 */

#include "audiostreamcore.h"

namespace audiostream {

std::optional<PacketParseResult> parsePacket(const QByteArray &packet)
{
    if (packet.size() != PacketSize) {
        return std::nullopt;
    }

    // Parse header: 2-byte sequence number, little-endian
    const auto *data = reinterpret_cast<const quint8 *>(packet.constData());
    auto sequenceNumber = static_cast<quint16>(data[0] | (data[1] << 8));

    PacketParseResult result;
    result.sequenceNumber = sequenceNumber;
    result.samples = packet.mid(HeaderSize, PayloadSize);
    return result;
}

double sampleRateForFormat(bool isNtsc)
{
    return isNtsc ? NtscSampleRate : PalSampleRate;
}

}  // namespace audiostream
