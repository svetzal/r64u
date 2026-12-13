#include "platformkeychain.h"

#include "utils/logging.h"

#include <memory>
#include <string>

// wincred.h relies on windows.h, so these must not be sorted
// clang-format off
#include <windows.h>
#include <wincred.h>
// clang-format on

// Passwords are generic credentials of the Windows Credential Manager, kept for this user on this
// computer and encoded as UTF-8.

namespace {

std::wstring targetName(const QString &service, const QString &account)
{
    return (service + QLatin1Char(':') + account).toStdWString();
}

struct CredentialDeleter
{
    void operator()(CREDENTIALW *credential) const { CredFree(credential); }
};

}  // namespace

bool PlatformKeychain::storePassword(const QString &service, const QString &account,
                                     const QString &password)
{
    if (password.isEmpty()) {
        return deletePassword(service, account);
    }

    std::wstring target = targetName(service, account);
    QByteArray secret = password.toUtf8();
    if (secret.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE) {
        qCDebug(LogConfig) << "The password is too long for the Credential Manager";
        return false;
    }

    CREDENTIALW credential = {};
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = target.data();
    credential.CredentialBlobSize = static_cast<DWORD>(secret.size());
    credential.CredentialBlob = reinterpret_cast<LPBYTE>(secret.data());
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE;

    if (CredWriteW(&credential, 0) == FALSE) {
        const DWORD error = GetLastError();
        qCDebug(LogConfig) << "The Credential Manager refused the password, error" << error;
        return false;
    }
    return true;
}

QString PlatformKeychain::retrievePassword(const QString &service, const QString &account)
{
    CREDENTIALW *found = nullptr;
    if (CredReadW(targetName(service, account).c_str(), CRED_TYPE_GENERIC, 0, &found) == FALSE) {
        return {};
    }
    const std::unique_ptr<CREDENTIALW, CredentialDeleter> credential(found);
    return QString::fromUtf8(reinterpret_cast<const char *>(credential->CredentialBlob),
                             static_cast<qsizetype>(credential->CredentialBlobSize));
}

bool PlatformKeychain::deletePassword(const QString &service, const QString &account)
{
    return CredDeleteW(targetName(service, account).c_str(), CRED_TYPE_GENERIC, 0) != FALSE ||
           GetLastError() == ERROR_NOT_FOUND;
}
