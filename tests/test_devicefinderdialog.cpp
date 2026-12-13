/**
 * @file test_devicefinderdialog.cpp
 * @brief Unit tests for DeviceFinderDialog, with a mock search.
 */

#include "mocks/mockdevicediscoveryservice.h"
#include "ui/devicefinderdialog.h"

#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QtTest>

using Outcome = IDeviceDiscoveryService::Outcome;

class TestDeviceFinderDialog : public QObject
{
    Q_OBJECT

private:
    static devicediscoverycore::DiscoveredDevice device(const QString &uniqueId,
                                                        const QString &address)
    {
        devicediscoverycore::DiscoveredDevice found;
        found.uniqueId = uniqueId;
        found.product = "C64 Ultimate (V1.50) 1.2.1";
        found.firmwareVersion = "1.2.1";
        found.coreVersion = "1.50";
        found.hostname = "C64-Ultimate-" + uniqueId;
        found.addresses = QStringList{address};
        return found;
    }

    static QTreeWidget *list(const DeviceFinderDialog &dialog)
    {
        return dialog.findChild<QTreeWidget *>("DeviceList");
    }
    static QLabel *label(const DeviceFinderDialog &dialog, const QString &name)
    {
        return dialog.findChild<QLabel *>(name);
    }
    static QPushButton *button(const DeviceFinderDialog &dialog, const QString &name)
    {
        return dialog.findChild<QPushButton *>(name);
    }

private slots:
    void testOpening_searchesAtOnce_alsoAtTheCurrentHost()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, "192.168.1.64");

        QVERIFY(discovery.isSearching());
        QCOMPARE(discovery.mockLastHosts(), QStringList{"192.168.1.64"});
        QVERIFY(label(dialog, "SearchStatus")->text().contains("Looking"));
        QVERIFY(!button(dialog, "SearchAgainButton")->isEnabled());
        QVERIFY(!button(dialog, "UseDeviceButton")->isEnabled());
        QVERIFY(label(dialog, "SearchAdvice")->isHidden());
    }

    void testDeviceAnswering_isListedAndSelectedWhileSearching()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, QString());

        discovery.mockAnswer(device("633661", "192.168.1.64"));

        QCOMPARE(list(dialog)->topLevelItemCount(), 1);
        const QTreeWidgetItem *row = list(dialog)->topLevelItem(0);
        QCOMPARE(row->text(0), QStringLiteral("C64 Ultimate"));
        QCOMPARE(row->text(1), QStringLiteral("C64-Ultimate-633661"));
        QCOMPARE(row->text(2), QStringLiteral("1.2.1"));
        QCOMPARE(row->text(3), QStringLiteral("192.168.1.64"));
        QVERIFY(button(dialog, "UseDeviceButton")->isEnabled());
        QCOMPARE(dialog.selectedAddress(), QStringLiteral("192.168.1.64"));
        QCOMPARE(dialog.selectedDevice().uniqueId, QStringLiteral("633661"));
    }

    void testSelection_staysWithTheUsersChoiceAsMoreAnswer()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, QString());
        discovery.mockAnswer(device("1", "192.168.1.1"));
        discovery.mockAnswer(device("2", "192.168.1.2"));
        list(dialog)->setCurrentItem(list(dialog)->topLevelItem(1));

        discovery.mockAnswer(device("3", "192.168.1.3"));

        QCOMPARE(dialog.selectedAddress(), QStringLiteral("192.168.1.2"));
    }

    void testTwoAddresses_areOneRowWithAChoice_preferringTheCurrentHost()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, "192.168.1.65");
        const auto *choice = dialog.findChild<QComboBox *>("AddressCombo");
        discovery.mockAnswer(device("633661", "192.168.1.64"));
        QVERIFY(choice->parentWidget()->isHidden());

        // The choice was not the user's, so the current host takes over when it is heard
        discovery.mockAnswer(device("633661", "192.168.1.65"));

        QCOMPARE(list(dialog)->topLevelItemCount(), 1);
        QVERIFY(!choice->parentWidget()->isHidden());
        QCOMPARE(choice->count(), 2);
        QCOMPARE(dialog.selectedAddress(), QStringLiteral("192.168.1.65"));
        QVERIFY(label(dialog, "AddressNote")->text().contains("wired"));
    }

    void testTwoAddresses_keepTheUsersChoiceWhenAThirdAnswers()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, "192.168.1.64");
        auto *choice = dialog.findChild<QComboBox *>("AddressCombo");
        discovery.mockAnswer(device("633661", "192.168.1.64"));
        discovery.mockAnswer(device("633661", "192.168.1.65"));
        choice->setCurrentText("192.168.1.65");
        emit choice->activated(1);

        discovery.mockAnswer(device("633661", "192.168.1.66"));

        QCOMPARE(dialog.selectedAddress(), QStringLiteral("192.168.1.65"));
    }

    void testNobodyAnswering_givesAdvice()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, QString());

        discovery.mockFinish(Outcome::Completed);

        QVERIFY(label(dialog, "SearchStatus")->text().contains("No device answered"));
        const QLabel *advice = label(dialog, "SearchAdvice");
        QVERIFY(!advice->isHidden());
        QVERIFY(advice->text().contains("Ultimate Ident Service"));
        QVERIFY(advice->text().contains("3.11"));
        QVERIFY(button(dialog, "SearchAgainButton")->isEnabled());
    }

    void testNothingSent_isToldApartFromNobodyAnswering()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, QString());

        discovery.mockFinish(Outcome::NothingSent);

        QVERIFY(label(dialog, "SearchStatus")->text().contains("could not be sent"));
        QVERIFY(!label(dialog, "SearchAdvice")->isHidden());
        QVERIFY(!label(dialog, "SearchAdvice")->text().contains("Ultimate Ident Service"));
    }

    void testFinished_saysHowManyWereFound()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, QString());
        discovery.mockAnswer(device("1", "192.168.1.1"));

        discovery.mockFinish();

        QVERIFY(label(dialog, "SearchStatus")->text().contains("1 device"));
        QVERIFY(label(dialog, "SearchAdvice")->isHidden());
    }

    void testSearchAgain_startsAfresh()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, QString());
        discovery.mockAnswer(device("1", "192.168.1.1"));
        discovery.mockFinish();

        button(dialog, "SearchAgainButton")->click();

        QCOMPARE(discovery.mockStartCallCount(), 2);
        QCOMPARE(list(dialog)->topLevelItemCount(), 0);
        QVERIFY(dialog.selectedAddress().isEmpty());
        QVERIFY(!button(dialog, "UseDeviceButton")->isEnabled());
    }

    void testDoubleClick_usesTheDevice_andEndsTheSearch()
    {
        MockDeviceDiscoveryService discovery;
        DeviceFinderDialog dialog(&discovery, QString());
        discovery.mockAnswer(device("1", "192.168.1.1"));

        emit list(dialog)->itemDoubleClicked(list(dialog)->topLevelItem(0), 0);

        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(!discovery.isSearching());
        QCOMPARE(dialog.selectedAddress(), QStringLiteral("192.168.1.1"));
    }

    void testCancel_endsTheSearch()
    {
        MockDeviceDiscoveryService discovery;
        DeviceFinderDialog dialog(&discovery, QString());

        dialog.reject();

        QVERIFY(!discovery.isSearching());
    }

    void testLabels_neverReadTextAsMarkup()
    {
        MockDeviceDiscoveryService discovery;
        const DeviceFinderDialog dialog(&discovery, QString());

        for (const QString &name : {"SearchStatus", "SearchAdvice", "AddressNote"}) {
            QCOMPARE(label(dialog, name)->textFormat(), Qt::PlainText);
        }
    }
};

QTEST_MAIN(TestDeviceFinderDialog)
#include "test_devicefinderdialog.moc"
