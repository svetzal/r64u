/**
 * @file test_devicerelocationcoordinator.cpp
 * @brief Unit tests for offering to follow the saved device to a new address.
 *
 * Uses the real DeviceConnectionManager with mock clients, a mock search, a mock
 * question and an in-memory credential store. Tests fire the timers themselves.
 */

#include "fakes/firetimer.h"
#include "mocks/mockcredentialstore.h"
#include "mocks/mockdevicediscoveryservice.h"
#include "mocks/mockftpclient.h"
#include "mocks/mockrelocationprompt.h"
#include "mocks/mockrestclient.h"
#include "services/deviceconnectionmanager.h"
#include "services/devicerelocationcoordinator.h"
#include "services/saveddeviceservice.h"

#include <QSettings>
#include <QSignalSpy>
#include <QtTest>

#include <memory>

using ConnectionState = DeviceConnectionManager::ConnectionState;

namespace {

constexpr char OldHost[] = "192.168.1.64";
constexpr char NewHost[] = "192.168.1.80";
constexpr char UniqueId[] = "633661";

/// Everything the coordinator works with, for a device that was connected to before.
struct Fixture
{
    Fixture()
    {
        savedDevice.setHost(OldHost);
        savedDevice.setPassword(OldHost, "secret");
        savedDevice.rememberIdentity(OldHost, {UniqueId, "c64u-lounge"});
        discovery.mockSetHostAddresses({OldHost});
        connection.setHost(OldHost);
    }

    [[nodiscard]] static devicediscoverycore::DiscoveredDevice device(const QString &address,
                                                                      const QString &id = UniqueId)
    {
        devicediscoverycore::DiscoveredDevice found;
        found.uniqueId = id;
        found.product = "C64 Ultimate";
        found.hostname = "c64u-lounge";
        found.addresses = QStringList{address};
        return found;
    }

    void connectSuccessfully(const QString &uniqueId = UniqueId)
    {
        DeviceInfo info;
        info.uniqueId = uniqueId;
        info.hostname = "c64u-lounge";
        connection.connectToDevice();
        rest->mockEmitInfoReceived(info);
        ftp->mockSetConnected(true);
    }

    /// Starts an attempt that gets no answer within the time allowed for one.
    [[nodiscard]] bool startSlowAttempt()
    {
        connection.connectToDevice();
        return fireTimer(coordinator, "SlowAttemptTimer");
    }

    void failAttempt() { rest->mockEmitConnectionError("Host is down"); }

    [[nodiscard]] ErrorSeverity lastSeverity() const
    {
        return errors.last().at(1).value<ErrorSeverity>();
    }

    MockRestClient *rest = new MockRestClient();
    MockFtpClient *ftp = new MockFtpClient();
    DeviceConnectionManager connection{rest, ftp};
    MockDeviceDiscoveryService discovery;
    MockCredentialStore credentials;
    SavedDeviceService savedDevice{&credentials};
    MockRelocationPrompt prompt;
    DeviceRelocationCoordinator coordinator{&connection, &discovery, &savedDevice, &prompt};
    QSignalSpy errors{&coordinator, &IErrorEmitter::errorReported};
};

}  // namespace

class TestDeviceRelocationCoordinator : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QCoreApplication::setOrganizationName("r64utest");
        QCoreApplication::setApplicationName("test_devicerelocationcoordinator");
        QSettings().clear();
    }

    void cleanup() { QSettings().clear(); }

    // === Remembering the device ===

    void testConnecting_remembersWhoAnswered()
    {
        Fixture f;

        f.connectSuccessfully("38C1BA");

        QCOMPARE(f.savedDevice.identityAt(OldHost).uniqueId, QStringLiteral("38C1BA"));
        QCOMPARE(f.savedDevice.identityAt(OldHost).hostname, QStringLiteral("c64u-lounge"));
    }

    void testConnecting_toADeviceWithoutAnId_forgetsTheFormerOne()
    {
        Fixture f;

        f.connectSuccessfully(QString());

        QVERIFY(f.savedDevice.identityAt(OldHost).uniqueId.isEmpty());
    }

    // === When to search ===

    void testSlowAttempt_searchesWhileTheAttemptGoesOn()
    {
        Fixture f;
        QSignalSpy looking(&f.coordinator, &DeviceRelocationCoordinator::lookingForDevice);

        f.connection.connectToDevice();
        QVERIFY(!f.discovery.isSearching());
        QVERIFY(fireTimer(f.coordinator, "SlowAttemptTimer"));

        QVERIFY(f.discovery.isSearching());
        QCOMPARE(f.discovery.mockLastHosts(), QStringList{QString(OldHost)});
        QCOMPARE(f.connection.state(), ConnectionState::Connecting);
        QCOMPARE(looking.count(), 1);
        QCOMPARE(looking.first().first().toString(), QStringLiteral("c64u-lounge"));
    }

    void testFastFailure_searchesAtOnce_andHoldsTheErrorBack()
    {
        Fixture f;
        f.connection.connectToDevice();

        f.failAttempt();

        QVERIFY(f.discovery.isSearching());
        QCOMPARE(f.errors.count(), 0);
        QVERIFY(!fireTimer(f.coordinator, "SlowAttemptTimer"));
    }

    void testGivingUpReconnecting_searchesOnce()
    {
        Fixture f;
        f.connectSuccessfully();
        f.rest->mockEmitConnectionError("Connection lost");
        QCOMPARE(f.connection.state(), ConnectionState::Reconnecting);
        f.errors.clear();

        while (f.connection.state() == ConnectionState::Reconnecting) {
            QCOMPARE(f.discovery.mockStartCallCount(), 0);
            QMetaObject::invokeMethod(&f.connection, "onReconnectTimer");
            f.failAttempt();
        }

        QCOMPARE(f.discovery.mockStartCallCount(), 1);
        QCOMPARE(f.errors.count(), 0);
        f.discovery.mockAnswer(Fixture::device(NewHost));
        f.prompt.mockAnswer(true);
        QCOMPARE(f.connection.state(), ConnectionState::Connecting);
        QCOMPARE(f.connection.host(), QString(NewHost));
    }

    void testUnknownDevice_isNotSearchedFor()
    {
        Fixture f;
        f.savedDevice.rememberIdentity(OldHost, {});

        QVERIFY(f.startSlowAttempt());
        f.failAttempt();

        QCOMPARE(f.discovery.mockStartCallCount(), 0);
        QCOMPARE(f.errors.count(), 1);
        QCOMPARE(f.lastSeverity(), ErrorSeverity::Critical);
    }

    void testAnotherSavedHost_isNotTakenForTheFormerDevice()
    {
        Fixture f;
        f.savedDevice.setHost("192.168.1.99");
        f.connection.setHost("192.168.1.99");

        QVERIFY(f.startSlowAttempt());
        f.failAttempt();

        QCOMPARE(f.discovery.mockStartCallCount(), 0);
        QCOMPARE(f.errors.count(), 1);
    }

    void testOldAddressAnswering_isNotSearchedFor()
    {
        Fixture f;
        f.connection.connectToDevice();
        f.rest->mockEmitInfoReceived(DeviceInfo());  // FTP is still on its way

        QVERIFY(fireTimer(f.coordinator, "SlowAttemptTimer"));

        QCOMPARE(f.discovery.mockStartCallCount(), 0);
    }

    // === What to ask ===

    void testFoundElsewhere_asksWhetherToConnectThere()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());

        f.discovery.mockAnswer(Fixture::device("192.168.1.70", "38C1BA"));  // someone else's
        QVERIFY(!f.prompt.mockIsShowing());
        f.discovery.mockAnswer(Fixture::device(NewHost));

        QVERIFY(f.prompt.mockIsShowing());
        QCOMPARE(f.prompt.mockLastDeviceName(), QStringLiteral("c64u-lounge"));
        QCOMPARE(f.prompt.mockLastNewAddress(), QString(NewHost));
        QVERIFY(!f.discovery.isSearching());
        QCOMPARE(f.errors.count(), 0);
    }

    void testFoundAtTheOldAddress_reportsTheErrorInstead()
    {
        Fixture f;
        f.connection.connectToDevice();
        f.failAttempt();

        f.discovery.mockAnswer(Fixture::device(OldHost));

        QCOMPARE(f.prompt.mockAskCallCount(), 0);
        QCOMPARE(f.errors.count(), 1);
        QCOMPARE(f.lastSeverity(), ErrorSeverity::Critical);
        QVERIFY(!f.discovery.isSearching());
    }

    void testFoundNowhere_reportsTheErrorOnce()
    {
        Fixture f;
        f.connection.connectToDevice();
        f.failAttempt();

        f.discovery.mockFinish();

        QCOMPARE(f.prompt.mockAskCallCount(), 0);
        QCOMPARE(f.errors.count(), 1);
        QCOMPARE(f.lastSeverity(), ErrorSeverity::Critical);
        QVERIFY(f.errors.last().at(3).toString().contains("Host is down"));
    }

    void testFoundNowhere_whileTheAttemptGoesOn_reportsItsLaterFailureAtOnce()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());
        f.discovery.mockFinish(IDeviceDiscoveryService::Outcome::NothingSent);
        QCOMPARE(f.errors.count(), 0);

        f.failAttempt();

        QCOMPARE(f.errors.count(), 1);
        QCOMPARE(f.discovery.mockStartCallCount(), 1);
    }

    void testSavedHostName_isLookedUpBeforeAsking()
    {
        Fixture f;
        f.savedDevice.setHost("c64u");
        f.savedDevice.rememberIdentity("c64u", {UniqueId, "c64u-lounge"});
        f.connection.setHost("c64u");
        f.discovery.mockSetHostAddresses({});
        f.discovery.mockSetLookingUpHosts(true);
        QVERIFY(f.startSlowAttempt());

        f.discovery.mockAnswer(Fixture::device(NewHost));
        QVERIFY(!f.prompt.mockIsShowing());

        // The name leads to the address it answers from: nothing has moved
        f.discovery.mockSetHostAddresses({NewHost});
        f.discovery.mockSetLookingUpHosts(false);
        f.discovery.mockFinish();
        QCOMPARE(f.prompt.mockAskCallCount(), 0);
    }

    void testSavedHostName_thatCannotBeLookedUp_isOfferedAfterTheSearch()
    {
        Fixture f;
        f.savedDevice.setHost("c64u");
        f.savedDevice.rememberIdentity("c64u", {UniqueId, "c64u-lounge"});
        f.connection.setHost("c64u");
        f.discovery.mockSetHostAddresses({});
        f.discovery.mockSetLookingUpHosts(true);
        QVERIFY(f.startSlowAttempt());
        f.discovery.mockAnswer(Fixture::device(NewHost));

        f.discovery.mockFinish();

        QVERIFY(f.prompt.mockIsShowing());
    }

    void testSomeoneElsesSearch_isIgnored()
    {
        Fixture f;

        f.discovery.mockAnswer(Fixture::device(NewHost));
        f.discovery.mockFinish();

        QCOMPARE(f.prompt.mockAskCallCount(), 0);
    }

    // === The answer ===

    void testAccepting_movesTheDevice_andConnectsWithoutAnError()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());
        f.discovery.mockAnswer(Fixture::device(NewHost));

        f.prompt.mockAnswer(true);

        QCOMPARE(f.savedDevice.host(), QString(NewHost));
        QCOMPARE(f.savedDevice.password(NewHost), QStringLiteral("secret"));
        QCOMPARE(f.connection.host(), QString(NewHost));
        QVERIFY(f.rest->hasPassword());
        QCOMPARE(f.connection.state(), ConnectionState::Connecting);
        QCOMPARE(f.rest->mockGetInfoCallCount(), 2);
        QCOMPARE(f.errors.count(), 0);
        // It can be followed again later
        QCOMPARE(f.savedDevice.identityAt(NewHost).uniqueId, QString(UniqueId));
    }

    void testAccepting_afterTheAttemptFailed_dropsItsError()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());
        f.discovery.mockAnswer(Fixture::device(NewHost));
        f.failAttempt();  // while the question is on the screen

        f.prompt.mockAnswer(true);

        QCOMPARE(f.connection.state(), ConnectionState::Connecting);
        QCOMPARE(f.errors.count(), 0);
    }

    void testDeclining_letsTheAttemptGoOn_andAsksNoMore()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());
        f.discovery.mockAnswer(Fixture::device(NewHost));

        f.prompt.mockAnswer(false);

        QCOMPARE(f.savedDevice.host(), QString(OldHost));
        QCOMPARE(f.connection.state(), ConnectionState::Connecting);
        f.failAttempt();
        QCOMPARE(f.errors.count(), 1);
        QCOMPARE(f.discovery.mockStartCallCount(), 1);
        QCOMPARE(f.prompt.mockAskCallCount(), 1);
    }

    void testDeclining_afterTheAttemptFailed_reportsItWithoutADialog()
    {
        Fixture f;
        f.connection.connectToDevice();
        f.failAttempt();
        f.discovery.mockAnswer(Fixture::device(NewHost));

        f.prompt.mockAnswer(false);

        QCOMPARE(f.errors.count(), 1);
        QCOMPARE(f.lastSeverity(), ErrorSeverity::Warning);
    }

    void testNextAttempt_asksAgain()
    {
        Fixture f;
        f.connection.connectToDevice();
        f.failAttempt();
        f.discovery.mockAnswer(Fixture::device(NewHost));
        f.prompt.mockAnswer(false);

        f.connection.connectToDevice();
        f.failAttempt();
        f.discovery.mockAnswer(Fixture::device(NewHost));

        QCOMPARE(f.prompt.mockAskCallCount(), 2);
        QVERIFY(f.prompt.mockIsShowing());
    }

    // === Second thoughts ===

    void testConnectingAfterAll_takesTheQuestionBack()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());
        f.discovery.mockAnswer(Fixture::device(NewHost));
        QVERIFY(f.prompt.mockIsShowing());

        f.rest->mockEmitInfoReceived(DeviceInfo());
        f.ftp->mockSetConnected(true);

        QCOMPARE(f.connection.state(), ConnectionState::Connected);
        QVERIFY(!f.prompt.mockIsShowing());
        QCOMPARE(f.savedDevice.host(), QString(OldHost));
    }

    void testConnectingAfterAll_endsTheSearch()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());

        f.rest->mockEmitInfoReceived(DeviceInfo());
        f.ftp->mockSetConnected(true);

        QVERIFY(!f.discovery.isSearching());
    }

    void testUserCancelling_endsTheSearch_andALateErrorStartsNoOther()
    {
        Fixture f;
        QVERIFY(f.startSlowAttempt());

        f.connection.disconnectFromDevice();

        QVERIFY(!f.discovery.isSearching());
        f.rest->mockEmitConnectionError("Timed out");
        QCOMPARE(f.discovery.mockStartCallCount(), 1);
    }

    void testUserCancellingEarly_startsNoSearchLater()
    {
        Fixture f;
        f.connection.connectToDevice();

        f.connection.disconnectFromDevice();

        QVERIFY(!fireTimer(f.coordinator, "SlowAttemptTimer"));
        f.rest->mockEmitConnectionError("Timed out");
        QCOMPARE(f.discovery.mockStartCallCount(), 0);
    }

    // === Preferences open ===

    void testDisabled_reportsErrorsAndAsksNothing()
    {
        Fixture f;
        f.coordinator.setEnabled(false);

        QVERIFY(f.startSlowAttempt());
        f.failAttempt();

        QCOMPARE(f.discovery.mockStartCallCount(), 0);
        QCOMPARE(f.errors.count(), 1);
    }

    void testDisabling_takesTheQuestionBack_andReportsTheErrorWithoutADialog()
    {
        Fixture f;
        f.connection.connectToDevice();
        f.failAttempt();
        f.discovery.mockAnswer(Fixture::device(NewHost));
        QVERIFY(f.prompt.mockIsShowing());

        f.coordinator.setEnabled(false);

        QVERIFY(!f.prompt.mockIsShowing());
        QCOMPARE(f.errors.count(), 1);
        QCOMPARE(f.lastSeverity(), ErrorSeverity::Warning);
    }

    void testOtherConnectionErrors_passStraightThrough()
    {
        Fixture f;
        f.connection.setHost(QString());

        f.connection.connectToDevice();

        QCOMPARE(f.errors.count(), 1);
        QVERIFY(f.errors.last().at(3).toString().contains("host"));
    }
};

QTEST_GUILESS_MAIN(TestDeviceRelocationCoordinator)
#include "test_devicerelocationcoordinator.moc"
