/**
 * @file test_saveddeviceservice.cpp
 * @brief Unit tests for SavedDeviceService, with an in-memory credential store.
 */

#include "mocks/mockcredentialstore.h"
#include "services/saveddeviceservice.h"

#include <QSettings>
#include <QtTest>

class TestSavedDeviceService : public QObject
{
    Q_OBJECT

private:
    static constexpr char OldHost[] = "192.168.1.64";
    static constexpr char NewHost[] = "192.168.1.80";

private slots:
    void init()
    {
        QCoreApplication::setOrganizationName("r64utest");
        QCoreApplication::setApplicationName("test_saveddeviceservice");
        QSettings().clear();
    }

    void cleanup() { QSettings().clear(); }

    void testHost_isTheOneSavedInPreferences()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);
        QVERIFY(device.host().isEmpty());

        device.setHost(OldHost);

        QCOMPARE(device.host(), QString(OldHost));
        QCOMPARE(QSettings().value("device/host").toString(), QString(OldHost));
    }

    void testPassword_isKeptPerHost()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);

        device.setPassword(OldHost, "secret");

        QCOMPARE(device.password(OldHost), QStringLiteral("secret"));
        QVERIFY(device.password(NewHost).isEmpty());
        QCOMPARE(credentials.retrievePassword("r64u", OldHost), QStringLiteral("secret"));
    }

    void testPassword_withoutAHost_isNotStored()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);

        device.setPassword(QString(), "secret");

        QCOMPARE(credentials.mockCount(), 0);
    }

    void testIdentity_belongsToTheAddressItWasSeenAt()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);

        device.rememberIdentity(OldHost, {"633661", "c64u"});

        QCOMPARE(device.identityAt(OldHost).uniqueId, QStringLiteral("633661"));
        QCOMPARE(device.identityAt(OldHost).hostname, QStringLiteral("c64u"));
        QVERIFY(device.identityAt(NewHost).uniqueId.isEmpty());
        QVERIFY(device.identityAt(QString()).uniqueId.isEmpty());
    }

    void testMoveTo_takesPasswordAndIdentityAlong()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);
        device.setHost(OldHost);
        device.setPassword(OldHost, "secret");
        device.setPassword(NewHost, "of whoever had that address before");
        device.rememberIdentity(OldHost, {"633661", "c64u"});

        device.moveTo(NewHost);

        QCOMPARE(device.host(), QString(NewHost));
        QCOMPARE(device.password(NewHost), QStringLiteral("secret"));
        QCOMPARE(device.identityAt(NewHost).uniqueId, QStringLiteral("633661"));
    }
};

QTEST_GUILESS_MAIN(TestSavedDeviceService)
#include "test_saveddeviceservice.moc"
