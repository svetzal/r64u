#include "saveddeviceservice.h"

#include <QSettings>

namespace {

constexpr char KeychainService[] = "r64u";

constexpr char HostKey[] = "device/host";
constexpr char KnownHostKey[] = "device/knownHost";
constexpr char KnownUniqueIdKey[] = "device/knownUniqueId";
constexpr char KnownHostnameKey[] = "device/knownHostname";

}  // namespace

SavedDeviceService::SavedDeviceService(ICredentialStore *credentials, QObject *parent)
    : IErrorEmitter(parent), credentials_(credentials)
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
    if (host.isEmpty()) {
        return {};
    }
    const auto unsaved = unsavedPasswords_.constFind(host);
    return unsaved != unsavedPasswords_.constEnd()
               ? *unsaved
               : credentials_->retrievePassword(KeychainService, host);
}

void SavedDeviceService::setPassword(const QString &host, const QString &password)
{
    if (host.isEmpty()) {
        return;
    }
    if (credentials_->storePassword(KeychainService, host, password)) {
        unsavedPasswords_.remove(host);
        return;
    }
    unsavedPasswords_.insert(host, password);
    if (!password.isEmpty()) {
        reportUnsavedPassword();
    }
}

void SavedDeviceService::reportUnsavedPassword()
{
    if (unsavedPasswordReported_) {
        return;
    }
    unsavedPasswordReported_ = true;
    emit errorReported(ErrorCategory::System, ErrorSeverity::Warning,
                       tr("Password not saved on this computer"),
                       tr("r64u uses it until you quit, then you need to enter it again"));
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
