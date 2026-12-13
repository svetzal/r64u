/**
 * @file test_platformkeychain.cpp
 * @brief Stores, reads and deletes a password in this computer's real credential store.
 *
 * Skips itself unless R64U_TEST_KEYCHAIN is set to 1, because it writes to the keychain,
 * Credential Manager or keyring of whoever runs it. It uses a service name of its own, so
 * r64u's passwords are left alone, and removes what it stored.
 *
 * With R64U_TEST_KEYCHAIN=unavailable it checks instead that a computer without a credential
 * store gets an answer rather than a crash.
 */

#include "services/platformkeychain.h"

#include <QtTest>

class TestPlatformKeychain : public QObject
{
    Q_OBJECT

private:
    const QString service_ = QStringLiteral("r64u-selftest");
    const QString account_ = QStringLiteral("192.0.2.64");

    static QString mode() { return qEnvironmentVariable("R64U_TEST_KEYCHAIN"); }

    void removeTestPasswords()
    {
        if (mode() == QLatin1String("1")) {
            PlatformKeychain::deletePassword(service_, account_);
            PlatformKeychain::deletePassword(service_, "other");
        }
    }

private slots:
    void initTestCase()
    {
        if (mode().isEmpty()) {
            QSKIP("Set R64U_TEST_KEYCHAIN=1 to try this computer's real credential store");
        }
    }

    void init()
    {
        const bool wantsNoStore =
            QByteArray(QTest::currentTestFunction()).startsWith("testUnavailable");
        if (wantsNoStore != (mode() == QLatin1String("unavailable"))) {
            QSKIP("For the other setting of R64U_TEST_KEYCHAIN");
        }
        removeTestPasswords();
    }

    void cleanup() { removeTestPasswords(); }

    void testStored_canBeRead()
    {
        QVERIFY(PlatformKeychain::storePassword(service_, account_, "secret"));

        QCOMPARE(PlatformKeychain::retrievePassword(service_, account_), QStringLiteral("secret"));
        QVERIFY(PlatformKeychain::retrievePassword(service_, "other").isEmpty());
    }

    void testStoredAgain_replacesTheOldOne()
    {
        QVERIFY(PlatformKeychain::storePassword(service_, account_, "a longer old one"));
        QVERIFY(PlatformKeychain::storePassword(service_, account_, "new"));

        QCOMPARE(PlatformKeychain::retrievePassword(service_, account_), QStringLiteral("new"));

        QVERIFY(PlatformKeychain::deletePassword(service_, account_));
        QVERIFY(PlatformKeychain::retrievePassword(service_, account_).isEmpty());
    }

    void testAccounts_areKeptApart()
    {
        QVERIFY(PlatformKeychain::storePassword(service_, account_, "one"));
        QVERIFY(PlatformKeychain::storePassword(service_, "other", "two"));
        QVERIFY(PlatformKeychain::deletePassword(service_, account_));

        QCOMPARE(PlatformKeychain::retrievePassword(service_, "other"), QStringLiteral("two"));
    }

    void testNonAsciiPassword_comesBackUnchanged()
    {
        const QString password = QString::fromUtf8("pässwörd £ \xE2\x82\xAC \xF0\x9F\x91\xBE");

        QVERIFY(PlatformKeychain::storePassword(service_, account_, password));

        QCOMPARE(PlatformKeychain::retrievePassword(service_, account_), password);
    }

    void testEmptyPassword_deletesTheStoredOne()
    {
        QVERIFY(PlatformKeychain::storePassword(service_, account_, "secret"));
        QVERIFY(PlatformKeychain::storePassword(service_, account_, QString()));

        QVERIFY(PlatformKeychain::retrievePassword(service_, account_).isEmpty());
    }

    void testAbsentPassword_readsAsEmptyAndDeletesWithoutError()
    {
        QVERIFY(PlatformKeychain::retrievePassword(service_, account_).isEmpty());
        QVERIFY(PlatformKeychain::deletePassword(service_, account_));
    }

    void testUnavailable_storingFailsAndReadingFindsNothing()
    {
        QVERIFY(!PlatformKeychain::storePassword(service_, account_, "secret"));
        QVERIFY(PlatformKeychain::retrievePassword(service_, account_).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPlatformKeychain)
#include "test_platformkeychain.moc"
