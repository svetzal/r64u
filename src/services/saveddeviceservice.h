#ifndef SAVEDDEVICESERVICE_H
#define SAVEDDEVICESERVICE_H

#include "icredentialstore.h"
#include "ierroremitter.h"

#include <QHash>
#include <QString>

/**
 * @brief Remembers the device r64u connects to: its address, password and identity.
 *
 * The address and identity live in QSettings, passwords in the credential store. A password
 * the store cannot save is remembered in memory until r64u quits, and the user is told so.
 *
 * The identity is what the device said about itself when it was last connected, and
 * is tied to the address it was reached at: once the user saves another address, it
 * no longer applies.
 */
class SavedDeviceService : public IErrorEmitter
{
    Q_OBJECT

public:
    /// Who a device says it is.
    struct Identity
    {
        QString uniqueId;  ///< Empty when not known
        QString hostname;  ///< For showing to the user, as plain text
    };

    /**
     * @param credentials Where passwords are kept (not owned, must outlive this).
     */
    explicit SavedDeviceService(ICredentialStore *credentials, QObject *parent = nullptr);

    /// The saved address or name of the device; empty when none is set.
    [[nodiscard]] QString host() const;
    void setHost(const QString &host);

    /// The password last set for a host; empty when there is none.
    [[nodiscard]] QString password(const QString &host) const;
    /// Remembers a password, or forgets it when @p password is empty.
    void setPassword(const QString &host, const QString &password);

    /// The identity of the device last connected to at @p host, empty if that was elsewhere.
    [[nodiscard]] Identity identityAt(const QString &host) const;
    void rememberIdentity(const QString &host, const Identity &identity);

    /**
     * @brief Follows the saved device to another address, with its password and identity.
     */
    void moveTo(const QString &newHost);

private:
    void reportUnsavedPassword();

    ICredentialStore *credentials_ = nullptr;
    /// By host: what the store could not save or, when empty, could not delete. Memory only.
    QHash<QString, QString> unsavedPasswords_;
    bool unsavedPasswordReported_ = false;
};

#endif  // SAVEDDEVICESERVICE_H
