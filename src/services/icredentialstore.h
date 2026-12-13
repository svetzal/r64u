#ifndef ICREDENTIALSTORE_H
#define ICREDENTIALSTORE_H

#include <QString>

/**
 * @brief Abstract interface for secure credential storage.
 *
 * The production implementation keeps passwords in the Keychain on macOS, the Credential
 * Manager on Windows, and the Secret Service (GNOME Keyring, KWallet) on Linux. Storing can
 * fail anywhere, for example when the keychain is locked, and always does where no Secret
 * Service is running or r64u was built without libsecret. The test implementation uses an
 * in-memory QHash.
 */
class ICredentialStore
{
public:
    virtual ~ICredentialStore() = default;

    /**
     * @brief Stores a password for the given service and account, replacing any earlier one.
     * @param service Service identifier (e.g. "r64u").
     * @param account Account identifier (e.g. device hostname).
     * @param password The password to store; an empty one deletes what was stored.
     * @return True if the password was stored successfully.
     */
    [[nodiscard]] virtual bool storePassword(const QString &service, const QString &account,
                                             const QString &password) = 0;

    /**
     * @brief Retrieves a password for the given service and account.
     * @param service Service identifier.
     * @param account Account identifier.
     * @return The stored password, or an empty string if not found or not readable.
     */
    [[nodiscard]] virtual QString retrievePassword(const QString &service,
                                                   const QString &account) = 0;

    /**
     * @brief Deletes a stored password.
     * @param service Service identifier.
     * @param account Account identifier.
     * @return True if there is no stored password any more, also when there was none before.
     */
    [[nodiscard]] virtual bool deletePassword(const QString &service, const QString &account) = 0;
};

#endif  // ICREDENTIALSTORE_H
