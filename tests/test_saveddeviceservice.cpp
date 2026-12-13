/**
 * @file test_saveddeviceservice.cpp
 * @brief Unit tests for SavedDeviceService, with an in-memory credential store.
 */

#include "mocks/mockcredentialstore.h"
#include "services/saveddeviceservice.h"

#include <QSettings>
#include <QSignalSpy>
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

    void testPassword_thatCannotBeSaved_isUsedUntilQuitting()
    {
        MockCredentialStore credentials;
        credentials.mockSetAvailable(false);
        {
            SavedDeviceService device(&credentials);
            device.setPassword(OldHost, "secret");
            QCOMPARE(device.password(OldHost), QStringLiteral("secret"));
            QVERIFY(device.password(NewHost).isEmpty());
        }

        const SavedDeviceService afterRestart(&credentials);
        QVERIFY(afterRestart.password(OldHost).isEmpty());
        QSettings settings;
        settings.setFallbacksEnabled(false);  // leave out macOS's own settings
        QVERIFY(settings.allKeys().isEmpty());
    }

    void testPassword_thatCannotBeSaved_isReportedOnceWithoutShowingIt()
    {
        MockCredentialStore credentials;
        credentials.mockSetAvailable(false);
        SavedDeviceService device(&credentials);
        QSignalSpy errors(&device, &IErrorEmitter::errorReported);

        device.setPassword(OldHost, "secret");
        device.setPassword(OldHost, "secret");
        device.setPassword(NewHost, "another");

        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
        for (const QVariant &argument : errors.first()) {
            QVERIFY(!argument.toString().contains("secret"));
        }
    }

    void testEmptyPassword_thatCannotBeSaved_isNotReported()
    {
        MockCredentialStore credentials;
        credentials.mockSetAvailable(false);
        SavedDeviceService device(&credentials);
        QSignalSpy errors(&device, &IErrorEmitter::errorReported);

        device.setPassword(OldHost, QString());

        QCOMPARE(errors.count(), 0);
    }

    void testPassword_savedAfterAll_replacesTheRememberedOne()
    {
        MockCredentialStore credentials;
        credentials.mockSetAvailable(false);
        SavedDeviceService device(&credentials);
        device.setPassword(OldHost, "remembered");

        credentials.mockSetAvailable(true);
        device.setPassword(OldHost, "saved");

        QCOMPARE(device.password(OldHost), QStringLiteral("saved"));
        QCOMPARE(credentials.retrievePassword("r64u", OldHost), QStringLiteral("saved"));
    }

    void testPassword_thatCannotReplaceTheSavedOne_isTheOneUsed()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);
        device.setPassword(OldHost, "saved");
        credentials.mockSetAvailable(false);
        device.setPassword(OldHost, "new");

        credentials.mockSetAvailable(true);

        QCOMPARE(device.password(OldHost), QStringLiteral("new"));
    }

    void testClearingThePassword_forgetsBothTheSavedAndTheRememberedOne()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);
        device.setPassword(OldHost, "saved");
        credentials.mockSetAvailable(false);
        device.setPassword(OldHost, "remembered");
        credentials.mockSetAvailable(true);

        device.setPassword(OldHost, QString());

        QVERIFY(device.password(OldHost).isEmpty());
        QCOMPARE(credentials.mockCount(), 0);
    }

    void testClearingThePassword_holdsEvenWhenTheStoreCannotForgetIt()
    {
        MockCredentialStore credentials;
        SavedDeviceService device(&credentials);
        device.setPassword(OldHost, "saved");
        credentials.mockSetAvailable(false);
        device.setPassword(OldHost, QString());

        credentials.mockSetAvailable(true);

        QVERIFY(device.password(OldHost).isEmpty());
    }

    void testMoveTo_takesAPasswordAlongThatCannotBeSaved()
    {
        MockCredentialStore credentials;
        credentials.mockSetAvailable(false);
        SavedDeviceService device(&credentials);
        device.setHost(OldHost);
        device.setPassword(OldHost, "secret");

        device.moveTo(NewHost);

        QCOMPARE(device.password(NewHost), QStringLiteral("secret"));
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
