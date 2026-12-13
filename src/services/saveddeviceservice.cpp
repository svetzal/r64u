#include "saveddeviceservice.h"

#include "utils/logging.h"

#include <QSettings>

namespace {

constexpr char KeychainService[] = "r64u";

constexpr char HostKey[] = "device/host";
constexpr char KnownHostKey[] = "device/knownHost";
constexpr char KnownUniqueIdKey[] = "device/knownUniqueId";
constexpr char KnownHostnameKey[] = "device/knownHostname";

}  // namespace

SavedDeviceService::SavedDeviceService(ICredentialStore *credentials) : credentials_(credentials)
{
    Q_ASSERT(credentials_ && "ICredentialStore is required");
}

QString SavedDeviceService::host() const
{
    return QSettings().value(HostKey).toString();
}

void SavedDeviceService::setHost(const QString &host)
{
    QSettings().setValue(HostKey, host);
}

QString SavedDeviceService::password(const QString &host) const
{
    return host.isEmpty() ? QString() : credentials_->retrievePassword(KeychainService, host);
}

void SavedDeviceService::setPassword(const QString &host, const QString &password)
{
    if (host.isEmpty()) {
        return;
    }
    if (!credentials_->storePassword(KeychainService, host, password)) {
        qCDebug(LogConfig) << "The password was not stored: no credential store available";
    }
}

SavedDeviceService::Identity SavedDeviceService::identityAt(const QString &host) const
{
    const QSettings settings;
    if (host.isEmpty() || settings.value(KnownHostKey).toString() != host) {
        return {};
    }
    return {settings.value(KnownUniqueIdKey).toString(),
            settings.value(KnownHostnameKey).toString()};
}

void SavedDeviceService::rememberIdentity(const QString &host, const Identity &identity)
{
    QSettings settings;
    settings.setValue(KnownHostKey, host);
    settings.setValue(KnownUniqueIdKey, identity.uniqueId);
    settings.setValue(KnownHostnameKey, identity.hostname);
}

void SavedDeviceService::moveTo(const QString &newHost)
{
    const QString oldHost = host();
    if (newHost == oldHost) {
        return;
    }
    setPassword(newHost, password(oldHost));
    rememberIdentity(newHost, identityAt(oldHost));
    setHost(newHost);
}
