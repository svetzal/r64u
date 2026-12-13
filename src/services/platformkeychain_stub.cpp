#include "platformkeychain.h"

// For builds without a credential store: Linux without libsecret, and tests that must keep out of
// the user's keychain. It stores nothing, so passwords last until r64u quits.

bool PlatformKeychain::storePassword(const QString &service, const QString &account,
                                     const QString &password)
{
    Q_UNUSED(service)
    Q_UNUSED(account)
    Q_UNUSED(password)
    return false;
}

QString PlatformKeychain::retrievePassword(const QString &service, const QString &account)
{
    Q_UNUSED(service)
    Q_UNUSED(account)
    return QString();
}

bool PlatformKeychain::deletePassword(const QString &service, const QString &account)
{
    Q_UNUSED(service)
    Q_UNUSED(account)
    return true;
}
