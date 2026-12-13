#include "devicediscoverycore.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <tuple>
#include <utility>

namespace devicediscoverycore {

namespace {

/// Text from a reply, made safe to keep and to show on one line.
QString cleanText(const QJsonValue &value)
{
    QString text = value.toString().left(MaxFieldLength);
    for (QChar &character : text) {
        if (!character.isPrint()) {
            character = QLatin1Char(' ');
        }
    }
    return text.simplified();
}

auto identityFields(const DiscoveredDevice &device)
{
    return std::tie(device.uniqueId, device.product, device.hostname, device.firmwareVersion,
                    device.coreVersion, device.passwordProtected);
}

bool isSameDevice(const DiscoveredDevice &a, const DiscoveredDevice &b)
{
    if (a.uniqueId.isEmpty() && b.uniqueId.isEmpty()) {
        return answersAtAnyOf(a, b.addresses);
    }
    return a.uniqueId == b.uniqueId;
}

/// Removes @p suffix from the end of @p text, unless nothing would be left.
void chopSuffix(QString &text, const QString &suffix)
{
    if (text.size() > suffix.size() && text.endsWith(suffix)) {
        text.chop(suffix.size());
    }
}

}  // namespace

bool DiscoveredDevice::operator==(const DiscoveredDevice &other) const
{
    return identityFields(*this) == identityFields(other) && addresses == other.addresses;
}

QByteArray buildRequest(const QByteArray &token)
{
    return QByteArrayLiteral("json") + token.left(MaxTokenSize);
}

std::optional<DiscoveredDevice> parseReply(const QByteArray &datagram, const QHostAddress &sender,
                                           const QByteArray &token)
{
    const QString address = ipv4Text(sender);
    if (address.isEmpty() || token.isEmpty() || datagram.size() > MaxReplySize) {
        return std::nullopt;
    }

    const QJsonDocument document = QJsonDocument::fromJson(datagram);
    if (!document.isObject()) {
        return std::nullopt;
    }
    const QJsonObject json = document.object();
    if (json.value(QLatin1String("your_string")).toString() != QString::fromLatin1(token)) {
        return std::nullopt;
    }

    DiscoveredDevice device;
    device.product = cleanText(json.value(QLatin1String("product")));
    if (device.product.isEmpty()) {
        return std::nullopt;
    }
    device.uniqueId = cleanText(json.value(QLatin1String("unique_id")));
    device.hostname = cleanText(json.value(QLatin1String("hostname")));
    device.firmwareVersion = cleanText(json.value(QLatin1String("firmware_version")));
    device.coreVersion = cleanText(json.value(QLatin1String("core_version")));
    device.passwordProtected = json.value(QLatin1String("password_protected")).toBool(false);
    device.addresses = QStringList{address};
    return device;
}

MergeResult merge(QList<DiscoveredDevice> &devices, const DiscoveredDevice &reply)
{
    const auto known =
        std::find_if(devices.begin(), devices.end(), [&reply](const DiscoveredDevice &device) {
            return isSameDevice(device, reply);
        });
    if (known == devices.end()) {
        if (devices.size() >= MaxDevices) {
            return MergeResult::Unchanged;
        }
        devices.append(reply);
        return MergeResult::Added;
    }

    DiscoveredDevice merged = reply;
    merged.addresses = known->addresses;
    for (const QString &address : reply.addresses) {
        if (!merged.addresses.contains(address) &&
            merged.addresses.size() < MaxAddressesPerDevice) {
            merged.addresses.append(address);
        }
    }
    if (merged == *known) {
        return MergeResult::Unchanged;
    }
    *known = std::move(merged);
    return MergeResult::Updated;
}

std::optional<DiscoveredDevice> findByUniqueId(const QList<DiscoveredDevice> &devices,
                                               const QString &uniqueId)
{
    if (uniqueId.isEmpty()) {
        return std::nullopt;
    }
    const auto found =
        std::find_if(devices.cbegin(), devices.cend(), [&uniqueId](const DiscoveredDevice &device) {
            return device.uniqueId == uniqueId;
        });
    return found == devices.cend() ? std::nullopt : std::make_optional(*found);
}

bool answersAtAnyOf(const DiscoveredDevice &device, const QStringList &addresses)
{
    return std::any_of(
        device.addresses.cbegin(), device.addresses.cend(),
        [&addresses](const QString &address) { return addresses.contains(address); });
}

QString productName(const DiscoveredDevice &device)
{
    QString name = device.product;
    if (!device.firmwareVersion.isEmpty()) {
        chopSuffix(name, QLatin1Char(' ') + device.firmwareVersion);
    }
    if (!device.coreVersion.isEmpty()) {
        chopSuffix(name, QStringLiteral(" (V%1)").arg(device.coreVersion));
    }
    return name;
}

QList<QHostAddress> broadcastTargets(const QList<LocalAddress> &localAddresses)
{
    QList<QHostAddress> targets;
    for (const LocalAddress &local : localAddresses) {
        const bool usable = local.isActive && !local.isLoopback && local.canBroadcast &&
                            local.broadcast.protocol() == QAbstractSocket::IPv4Protocol;
        if (usable && !targets.contains(local.broadcast)) {
            targets.append(local.broadcast);
        }
    }
    const QHostAddress everywhere(QHostAddress::Broadcast);
    if (!targets.contains(everywhere)) {
        targets.append(everywhere);
    }
    return targets;
}

QString ipv4Text(const QHostAddress &address)
{
    bool hasIpv4Form = false;
    const quint32 ipv4 = address.toIPv4Address(&hasIpv4Form);
    return hasIpv4Form && ipv4 != 0 ? QHostAddress(ipv4).toString() : QString();
}

}  // namespace devicediscoverycore
