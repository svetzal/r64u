// GIO's headers have a member called "signals", which Qt would otherwise define as a macro
#define QT_NO_KEYWORDS

#include "platformkeychain.h"

#include "utils/logging.h"

#include <libsecret/secret.h>
#include <memory>

// Passwords go to whichever Secret Service the desktop provides, such as GNOME Keyring or KWallet.

namespace {

struct PasswordDeleter
{
    void operator()(gchar *password) const { secret_password_free(password); }
};

const SecretSchema *passwordSchema()
{
    static const SecretSchema schema = {
        "com.svetzal.r64u",
        SECRET_SCHEMA_NONE,
        {{"service", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"account", SECRET_SCHEMA_ATTRIBUTE_STRING}}};
    return &schema;
}

/// Logs what went wrong, if anything did, and frees the error.
bool succeeded(GError *error)
{
    if (!error) {
        return true;
    }
    qCDebug(LogConfig) << "Secret Service:" << error->message;
    g_error_free(error);
    return false;
}

}  // namespace

bool PlatformKeychain::storePassword(const QString &service, const QString &account,
                                     const QString &password)
{
    if (password.isEmpty()) {
        return deletePassword(service, account);
    }

    const QString label = QStringLiteral("%1: %2").arg(service, account);
    GError *error = nullptr;
    secret_password_store_sync(passwordSchema(), SECRET_COLLECTION_DEFAULT,
                               label.toUtf8().constData(), password.toUtf8().constData(), nullptr,
                               &error, "service", service.toUtf8().constData(), "account",
                               account.toUtf8().constData(), nullptr);
    return succeeded(error);
}

QString PlatformKeychain::retrievePassword(const QString &service, const QString &account)
{
    GError *error = nullptr;
    const std::unique_ptr<gchar, PasswordDeleter> password(secret_password_lookup_sync(
        passwordSchema(), nullptr, &error, "service", service.toUtf8().constData(), "account",
        account.toUtf8().constData(), nullptr));
    return succeeded(error) ? QString::fromUtf8(password.get()) : QString();
}

bool PlatformKeychain::deletePassword(const QString &service, const QString &account)
{
    // Its result only says whether there was a password to delete
    GError *error = nullptr;
    secret_password_clear_sync(passwordSchema(), nullptr, &error, "service",
                               service.toUtf8().constData(), "account",
                               account.toUtf8().constData(), nullptr);
    return succeeded(error);
}
