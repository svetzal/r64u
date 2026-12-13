#ifndef DEVICEDISCOVERYCORE_H
#define DEVICEDISCOVERYCORE_H

#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

/**
 * @brief Pure functions for the Ultimate's ident service, which finds devices on the network.
 *
 * A request is `json` followed by a token, sent by UDP to IdentPort. Every device
 * that hears it answers the sender with a JSON object that repeats the token.
 * Anything on the network can send such an answer, so replies are untrusted.
 */
namespace devicediscoverycore {

/// UDP port the ident service listens on.
inline constexpr quint16 IdentPort = 64;

/// Longest token the device repeats; it cuts off anything after this.
inline constexpr qsizetype MaxTokenSize = 32;

/// Replies larger than this are not from the ident service (real ones are about 300 bytes).
inline constexpr qsizetype MaxReplySize = 2048;

/// Longest text kept from any field of a reply.
inline constexpr qsizetype MaxFieldLength = 64;

/// Most devices kept from one search.
inline constexpr qsizetype MaxDevices = 64;

/// Most addresses kept for one device.
inline constexpr qsizetype MaxAddressesPerDevice = 8;

/**
 * @brief One device that answered a search.
 *
 * All text is free of control characters and limited in length, but is still the
 * sender's own words: show it as plain text only. Fields the device left out are empty.
 */
struct DiscoveredDevice
{
    QString uniqueId;         ///< Same value as DeviceInfo::uniqueId; empty when switched off
    QString product;          ///< Product title, which usually ends in the versions
    QString hostname;         ///< Network hostname
    QString firmwareVersion;  ///< Firmware version, e.g. "1.2.1"
    QString coreVersion;      ///< C64 core version, e.g. "1.50"; empty on the cartridges
    bool passwordProtected = false;  ///< The device wants its network password
    QStringList addresses;           ///< IPv4 addresses it answered from, first heard first

    bool operator==(const DiscoveredDevice &other) const;
    bool operator!=(const DiscoveredDevice &other) const { return !(*this == other); }
};

/**
 * @brief One address of one of this computer's network interfaces.
 */
struct LocalAddress
{
    QHostAddress broadcast;  ///< Broadcast address of its network; null if it has none
    bool isActive = false;   ///< The interface is up and running
    bool isLoopback = false;
    bool canBroadcast = false;
};

/// What merging a reply did to the list of devices.
enum class MergeResult {
    Added,      ///< A device not heard of before
    Updated,    ///< A known device with something new, such as a second address
    Unchanged,  ///< Nothing new
};

/**
 * @brief Builds the request datagram that makes devices identify themselves.
 * @param token Text each reply must repeat; only the first MaxTokenSize bytes are used.
 */
[[nodiscard]] QByteArray buildRequest(const QByteArray &token);

/**
 * @brief Reads one reply.
 * @param datagram The datagram as received.
 * @param sender Where it came from, which is the device's address.
 * @param token The token of the current search.
 * @return The device, or nullopt if this is not an answer to the current search.
 */
[[nodiscard]] std::optional<DiscoveredDevice>
parseReply(const QByteArray &datagram, const QHostAddress &sender, const QByteArray &token);

/**
 * @brief Adds a reply to the devices found so far.
 *
 * Devices are the same when their unique ids are, or, for devices without one, when
 * they answer from the same address. A device keeps its place in the list, and every
 * address it has answered from.
 */
MergeResult merge(QList<DiscoveredDevice> &devices, const DiscoveredDevice &reply);

/**
 * @brief Finds the device with the given unique id.
 * @return The device, or nullopt if it is not there or @p uniqueId is empty.
 */
[[nodiscard]] std::optional<DiscoveredDevice> findByUniqueId(const QList<DiscoveredDevice> &devices,
                                                             const QString &uniqueId);

/**
 * @brief True if the device answered from at least one of the addresses.
 */
[[nodiscard]] bool answersAtAnyOf(const DiscoveredDevice &device, const QStringList &addresses);

/**
 * @brief The product title without the versions it ends in.
 *
 * "C64 Ultimate (V1.50) 1.2.1" becomes "C64 Ultimate".
 */
[[nodiscard]] QString productName(const DiscoveredDevice &device);

/**
 * @brief The addresses to send a request to so that every attached network hears it.
 *
 * The broadcast address of each network, and the general one (255.255.255.255).
 */
[[nodiscard]] QList<QHostAddress> broadcastTargets(const QList<LocalAddress> &localAddresses);

/**
 * @brief The plain IPv4 text of an address, also when it is an IPv4-mapped IPv6 address.
 * @return The text, or an empty string if the address has no IPv4 form.
 */
[[nodiscard]] QString ipv4Text(const QHostAddress &address);

}  // namespace devicediscoverycore

#endif  // DEVICEDISCOVERYCORE_H
