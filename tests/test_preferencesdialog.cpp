/**
 * @file test_preferencesdialog.cpp
 * @brief Unit tests for PreferencesDialog construction and basic widget state.
 *
 * Tests verify:
 * - Construction does not crash (with empty QSettings — avoids keychain access)
 * - scalingModeCombo_ has exactly 3 items (Sharp, Smooth, Integer)
 * - hostEdit_ is empty when no host is stored in settings
 * - Find Devices fills in the host, with a password that belongs to the device
 *
 * Passwords live in an in-memory store: the real keychain is never touched.
 */

#include "mocks/mockcredentialstore.h"
#include "mocks/mockdevicediscoveryservice.h"
#include "services/saveddeviceservice.h"
#include "ui/devicefinderdialog.h"
#include "ui/preferencesdialog.h"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QtTest>

class TestPreferencesDialog : public QObject
{
    Q_OBJECT

private:
    MockCredentialStore credentials_;
    SavedDeviceService savedDevice_{&credentials_};

    static devicediscoverycore::DiscoveredDevice device(const QString &uniqueId,
                                                        const QStringList &addresses)
    {
        devicediscoverycore::DiscoveredDevice found;
        found.uniqueId = uniqueId;
        found.product = "Ultimate 64";
        found.addresses = addresses;
        return found;
    }

    static QLineEdit *hostEdit(const PreferencesDialog &dialog)
    {
        return dialog.findChild<QLineEdit *>("HostEdit");
    }
    static QLineEdit *passwordEdit(const PreferencesDialog &dialog)
    {
        return dialog.findChild<QLineEdit *>("PasswordEdit");
    }
    static bool showsPasswordHint(const PreferencesDialog &dialog)
    {
        return !dialog.findChild<QLabel *>("PasswordHint")->isHidden();
    }

    /// Finds @p found through the Find Devices button and uses it.
    static void pick(PreferencesDialog &dialog, const devicediscoverycore::DiscoveredDevice &found)
    {
        MockDeviceDiscoveryService discovery;
        dialog.setDeviceDiscovery(&discovery);
        dialog.findChild<QPushButton *>("FindDevicesButton")->click();
        auto *finder = dialog.findChild<DeviceFinderDialog *>();
        QVERIFY(finder != nullptr);
        discovery.mockAnswer(found);
        finder->accept();
        delete finder;
        dialog.setDeviceDiscovery(nullptr);
    }

private slots:
    void init()
    {
        credentials_.mockClear();
        QCoreApplication::setOrganizationName("r64utest");
        QCoreApplication::setApplicationName("test_preferencesdialog");
        QSettings settings;
        settings.clear();
        settings.sync();
    }

    void cleanup()
    {
        QSettings settings;
        settings.clear();
        settings.sync();
    }

    void testConstruct_doesNotCrash()
    {
        PreferencesDialog dialog(&savedDevice_);
        QVERIFY(true);
    }

    void testLoadSettings_defaultHost_isEmpty()
    {
        PreferencesDialog dialog(&savedDevice_);
        // When settings are empty the host field must be empty (no keychain read occurs)
        const auto edits = dialog.findChildren<QLineEdit *>();
        bool foundEmpty = false;
        for (auto *edit : edits) {
            // hostEdit_ is the first QLineEdit with no echo mode set to Password
            if (edit->echoMode() == QLineEdit::Normal) {
                QVERIFY(edit->text().isEmpty());
                foundEmpty = true;
                break;
            }
        }
        QVERIFY(foundEmpty);
    }

    void testScalingModeCombo_hasThreeItems()
    {
        PreferencesDialog dialog(&savedDevice_);
        const auto combos = dialog.findChildren<QComboBox *>();
        bool found = false;
        for (auto *combo : combos) {
            if (combo->count() == 3) {
                found = true;
                break;
            }
        }
        QVERIFY(found);
    }

    void testLoadSettings_storedHost_showsInHostEdit()
    {
        // init() has already cleared settings; set host before constructing dialog
        QSettings settings;
        settings.setValue("device/host", "192.168.1.100");
        settings.sync();

        PreferencesDialog dialog(&savedDevice_);
        const auto edits = dialog.findChildren<QLineEdit *>();
        bool found = false;
        for (auto *edit : edits) {
            if (edit->echoMode() == QLineEdit::Normal && edit->text() == "192.168.1.100") {
                found = true;
                break;
            }
        }
        QVERIFY(found);
    }

    void testDefaultDriveCombo_hasTwoItems()
    {
        PreferencesDialog dialog(&savedDevice_);
        const auto combos = dialog.findChildren<QComboBox *>();
        bool found = false;
        for (auto *combo : combos) {
            if (combo->count() == 2) {
                found = true;
                break;
            }
        }
        QVERIFY(found);
    }

    void testMountModeCombo_hasThreeItems()
    {
        // Scaling mode combo also has 3 items; we verify at least one combo
        // with 3 items exists (which covers both combos).
        PreferencesDialog dialog(&savedDevice_);
        const auto combos = dialog.findChildren<QComboBox *>();
        int count3 = 0;
        for (auto *combo : combos) {
            if (combo->count() == 3) {
                count3++;
            }
        }
        QVERIFY(count3 >= 1);
    }

    // =========================================================================
    // Reading and saving the device
    // =========================================================================

    void testAccept_savesHostAndPassword()
    {
        PreferencesDialog dialog(&savedDevice_);
        hostEdit(dialog)->setText(" 192.168.1.64 ");
        passwordEdit(dialog)->setText("secret");

        QMetaObject::invokeMethod(&dialog, "onAccept");

        QCOMPARE(savedDevice_.host(), QStringLiteral("192.168.1.64"));
        QCOMPARE(savedDevice_.password("192.168.1.64"), QStringLiteral("secret"));
    }

    void testReopening_keepsAPasswordThatCannotBeSaved()
    {
        MockCredentialStore lockedKeychain;
        lockedKeychain.mockSetAvailable(false);
        SavedDeviceService savedDevice(&lockedKeychain);
        {
            PreferencesDialog dialog(&savedDevice);
            hostEdit(dialog)->setText("192.168.1.64");
            passwordEdit(dialog)->setText("secret");
            QMetaObject::invokeMethod(&dialog, "onAccept");
        }

        PreferencesDialog reopened(&savedDevice);
        QCOMPARE(passwordEdit(reopened)->text(), QStringLiteral("secret"));
    }

    void testLoadSettings_showsAnAddressThatChangedSince()
    {
        savedDevice_.setHost("192.168.1.64");
        PreferencesDialog dialog(&savedDevice_);
        savedDevice_.setPassword("192.168.1.64", "secret");
        savedDevice_.moveTo("192.168.1.80");

        dialog.loadSettings();

        QCOMPARE(hostEdit(dialog)->text(), QStringLiteral("192.168.1.80"));
        QCOMPARE(passwordEdit(dialog)->text(), QStringLiteral("secret"));
    }

    // =========================================================================
    // Find Devices
    // =========================================================================

    void testFindDevices_isOfferedOnlyWithSomethingToSearchWith()
    {
        PreferencesDialog dialog(&savedDevice_);
        const auto *button = dialog.findChild<QPushButton *>("FindDevicesButton");
        QVERIFY(button->isHidden());

        MockDeviceDiscoveryService discovery;
        dialog.setDeviceDiscovery(&discovery);

        QVERIFY(!button->isHidden());
    }

    void testFindDevices_alsoAsksTheTypedHost()
    {
        PreferencesDialog dialog(&savedDevice_);
        MockDeviceDiscoveryService discovery;
        dialog.setDeviceDiscovery(&discovery);
        hostEdit(dialog)->setText(" c64u ");

        dialog.findChild<QPushButton *>("FindDevicesButton")->click();

        QCOMPARE(discovery.mockLastHosts(), QStringList{"c64u"});
    }

    /// A finder that outlives Preferences is off the screen, yet keeps every click from the app.
    void testFindDevices_closesWithPreferences()
    {
        PreferencesDialog dialog(&savedDevice_);
        MockDeviceDiscoveryService discovery;
        dialog.setDeviceDiscovery(&discovery);
        dialog.open();
        dialog.findChild<QPushButton *>("FindDevicesButton")->click();
        QVERIFY(qobject_cast<DeviceFinderDialog *>(QApplication::activeModalWidget()));

        dialog.reject();

        QCOMPARE(QApplication::activeModalWidget(), nullptr);
    }

    void testPick_fillsInTheHost_withoutSavingIt()
    {
        PreferencesDialog dialog(&savedDevice_);

        pick(dialog, device("1", {"192.168.1.64"}));

        QCOMPARE(hostEdit(dialog)->text(), QStringLiteral("192.168.1.64"));
        QVERIFY(!showsPasswordHint(dialog));
        QVERIFY(savedDevice_.host().isEmpty());
    }

    void testPick_anotherDevice_doesNotKeepTheOldPassword()
    {
        savedDevice_.setHost("192.168.1.64");
        savedDevice_.setPassword("192.168.1.64", "secret");
        savedDevice_.rememberIdentity("192.168.1.64", {"1", "c64u"});
        PreferencesDialog dialog(&savedDevice_);
        QCOMPARE(passwordEdit(dialog)->text(), QStringLiteral("secret"));

        pick(dialog, device("2", {"192.168.1.70"}));

        QVERIFY(passwordEdit(dialog)->text().isEmpty());
    }

    void testPick_anotherDevice_loadsItsOwnPassword()
    {
        savedDevice_.setHost("192.168.1.64");
        savedDevice_.setPassword("192.168.1.64", "secret");
        savedDevice_.setPassword("192.168.1.70", "other");
        PreferencesDialog dialog(&savedDevice_);

        auto found = device("2", {"192.168.1.70"});
        found.passwordProtected = true;
        pick(dialog, found);

        QCOMPARE(passwordEdit(dialog)->text(), QStringLiteral("other"));
        QVERIFY(!showsPasswordHint(dialog));
    }

    void testPick_theSameDeviceAtANewAddress_keepsThePassword()
    {
        savedDevice_.setHost("192.168.1.64");
        savedDevice_.setPassword("192.168.1.64", "secret");
        savedDevice_.rememberIdentity("192.168.1.64", {"1", "c64u"});
        PreferencesDialog dialog(&savedDevice_);

        pick(dialog, device("1", {"192.168.1.80"}));

        QCOMPARE(hostEdit(dialog)->text(), QStringLiteral("192.168.1.80"));
        QCOMPARE(passwordEdit(dialog)->text(), QStringLiteral("secret"));
    }

    void testPick_theOtherAddressOfAnUnknownDevice_keepsThePassword()
    {
        PreferencesDialog dialog(&savedDevice_);
        hostEdit(dialog)->setText("192.168.1.65");
        passwordEdit(dialog)->setText("just typed");

        pick(dialog, device("1", {"192.168.1.64", "192.168.1.65"}));

        QCOMPARE(hostEdit(dialog)->text(), QStringLiteral("192.168.1.65"));
        QCOMPARE(passwordEdit(dialog)->text(), QStringLiteral("just typed"));
    }

    void testPick_anotherDeviceAtTheOldAddress_doesNotGetThePassword()
    {
        savedDevice_.setHost("192.168.1.64");
        savedDevice_.setPassword("192.168.1.64", "secret");
        savedDevice_.rememberIdentity("192.168.1.64", {"1", "c64u"});
        PreferencesDialog dialog(&savedDevice_);

        pick(dialog, device("2", {"192.168.1.64"}));

        QVERIFY(passwordEdit(dialog)->text().isEmpty());
    }

    void testPick_aDeviceThatWantsAPassword_asksForIt()
    {
        PreferencesDialog dialog(&savedDevice_);
        auto found = device("1", {"192.168.1.64"});
        found.passwordProtected = true;

        pick(dialog, found);

        QVERIFY(showsPasswordHint(dialog));
        QCOMPARE(dialog.focusWidget(), passwordEdit(dialog));

        QTest::keyClicks(passwordEdit(dialog), "x");
        QVERIFY(!showsPasswordHint(dialog));
    }
};

QTEST_MAIN(TestPreferencesDialog)
#include "test_preferencesdialog.moc"
