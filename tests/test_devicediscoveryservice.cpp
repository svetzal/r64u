/**
 * @file test_devicediscoveryservice.cpp
 * @brief Tests DeviceDiscoveryService against fake devices on the loopback interface.
 *
 * Nothing is broadcast: every service here gets its targets from the test. The timers
 * are far too long to fire by themselves; tests fire them.
 */

#include "fakes/fakeidentdevice.h"
#include "fakes/firetimer.h"
#include "mocks/mocknetworkinterfaceprovider.h"

#include <QSignalSpy>
#include <QtTest>

#include <memory>

// Use angle brackets to force include path search order (avoids tests/services shadow)
#include <services/devicediscoveryservice.h>

using Outcome = IDeviceDiscoveryService::Outcome;

class TestDeviceDiscoveryService : public QObject
{
    Q_OBJECT

private:
    static std::unique_ptr<DeviceDiscoveryService>
    makeService(quint16 port, const QList<QHostAddress> &targets = {QHostAddress::LocalHost})
    {
        DeviceDiscoveryService::Options options;
        options.port = port;
        options.broadcastTargets = targets;
        options.repeatInterval = std::chrono::hours(1);
        options.duration = std::chrono::hours(1);
        return std::make_unique<DeviceDiscoveryService>(
            std::make_unique<MockNetworkInterfaceProvider>(), options);
    }

private slots:
    void testSearch_findsADeviceThatAnswers()
    {
        FakeIdentDevice device;
        const auto service = makeService(device.port());
        QSignalSpy changed(service.get(), &IDeviceDiscoveryService::devicesChanged);

        service->start({});

        QVERIFY(service->isSearching());
        QTRY_COMPARE(changed.count(), 1);
        QCOMPARE(service->devices().size(), 1);
        QCOMPARE(service->devices().first().uniqueId, QStringLiteral("633661"));
        QCOMPARE(service->devices().first().addresses, QStringList{QStringLiteral("127.0.0.1")});
        QVERIFY(device.requests().first().startsWith("json"));
        QVERIFY(device.requests().first().size() > 4);
    }

    void testSearch_aDeviceThatAnswersTwice_isListedOnce()
    {
        FakeIdentDevice device;
        const QByteArray reply =
            R"({"product":"Ultimate 64","your_string":"@TOKEN@","unique_id":"1"})";
        const QByteArray last =
            R"({"product":"Ultimate 64","your_string":"@TOKEN@","unique_id":"2"})";
        device.setAnswers({reply, reply, last});
        const auto service = makeService(device.port());

        service->start({});

        QTRY_COMPARE(service->devices().size(), 2);
    }

    void testSearch_ignoresWhatIsNotAnAnswerToIt()
    {
        FakeIdentDevice device;
        device.setAnswers({"", "not json", R"({"product":"Stranger","your_string":"old"})",
                           QByteArray(60000 / 10, 'x'),
                           R"({"product":"Ultimate 64","your_string":"@TOKEN@"})"});
        const auto service = makeService(device.port());

        service->start({});

        QTRY_COMPARE(service->devices().size(), 1);
        QCOMPARE(service->devices().first().product, QStringLiteral("Ultimate 64"));
    }

    void testSearch_asksAgain_becauseDatagramsGetLost()
    {
        FakeIdentDevice device;
        device.setAnswers({});
        const auto service = makeService(device.port());
        service->start({});
        QTRY_COMPARE(device.requests().size(), 1);

        QVERIFY(fireTimer(*service, "RepeatTimer"));

        QTRY_COMPARE(device.requests().size(), 2);
        QCOMPARE(device.requests().at(0), device.requests().at(1));
    }

    void testSearch_endsWhenItsTimeIsUp()
    {
        FakeIdentDevice device;
        const auto service = makeService(device.port());
        QSignalSpy finished(service.get(), &IDeviceDiscoveryService::finished);
        QSignalSpy errors(service.get(), &IErrorEmitter::errorReported);
        service->start({});

        QVERIFY(fireTimer(*service, "EndTimer"));

        QCOMPARE(finished.count(), 1);
        QCOMPARE(finished.first().first().value<Outcome>(), Outcome::Completed);
        QCOMPARE(errors.count(), 0);
        QVERIFY(!service->isSearching());
        QVERIFY(!fireTimer(*service, "RepeatTimer"));
    }

    void testSearch_whenNothingCouldBeSent_saysSo()
    {
        // An IPv4 socket cannot send to an IPv6 address
        const auto service = makeService(64, {QHostAddress(QHostAddress::LocalHostIPv6)});
        QSignalSpy finished(service.get(), &IDeviceDiscoveryService::finished);
        QSignalSpy errors(service.get(), &IErrorEmitter::errorReported);

        service->start({});
        QCOMPARE(finished.count(), 0);
        QVERIFY(fireTimer(*service, "EndTimer"));

        QCOMPARE(finished.count(), 1);
        QCOMPARE(finished.first().first().value<Outcome>(), Outcome::NothingSent);
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
    }

    void testSearch_oneNetworkFailing_leavesTheOthers()
    {
        FakeIdentDevice device;
        const auto service = makeService(device.port(), {QHostAddress(QHostAddress::LocalHostIPv6),
                                                         QHostAddress(QHostAddress::LocalHost)});
        QSignalSpy finished(service.get(), &IDeviceDiscoveryService::finished);

        service->start({});

        QTRY_COMPARE(service->devices().size(), 1);
        QVERIFY(fireTimer(*service, "EndTimer"));
        QCOMPARE(finished.first().first().value<Outcome>(), Outcome::Completed);
    }

    void testSearch_aComputerWithoutTheService_doesNotEndIt()
    {
        // Its refusal comes back as an ICMP message, which Windows turns into a socket error
        quint16 closedPort = 0;
        {
            const FakeIdentDevice gone;
            closedPort = gone.port();
        }
        const auto service = makeService(closedPort);
        QSignalSpy finished(service.get(), &IDeviceDiscoveryService::finished);

        service->start({});
        QVERIFY(fireTimer(*service, "RepeatTimer"));
        QCoreApplication::processEvents();

        QVERIFY(service->isSearching());
        QCOMPARE(finished.count(), 0);
    }

    void testSearch_asksTheGivenHostDirectly()
    {
        FakeIdentDevice device;
        const auto service = makeService(device.port(), {});

        service->start({QString(), QStringLiteral(" 127.0.0.1 ")});

        QCOMPARE(service->hostAddresses(), QStringList{QStringLiteral("127.0.0.1")});
        QVERIFY(!service->isLookingUpHosts());
        QTRY_COMPARE(service->devices().size(), 1);
    }

    void testSearch_looksUpAHostNameInTheBackground()
    {
        FakeIdentDevice device;
        const auto service = makeService(device.port(), {});

        service->start({QStringLiteral("localhost")});

        QVERIFY(service->isLookingUpHosts());
        QTRY_COMPARE(service->devices().size(), 1);
        QVERIFY(!service->isLookingUpHosts());
        QCOMPARE(service->hostAddresses(), QStringList{QStringLiteral("127.0.0.1")});
    }

    void testStop_endsTheSearchWithoutAWord_andKeepsTheDevices()
    {
        FakeIdentDevice device;
        const auto service = makeService(device.port());
        QSignalSpy finished(service.get(), &IDeviceDiscoveryService::finished);
        service->start({});
        QTRY_COMPARE(service->devices().size(), 1);

        service->stop();

        QVERIFY(!service->isSearching());
        QCOMPARE(service->devices().size(), 1);
        QVERIFY(!fireTimer(*service, "EndTimer"));
        QCOMPARE(finished.count(), 0);
    }

    void testStop_fromWithinASignal_isSafe()
    {
        FakeIdentDevice device;
        device.setAnswers({R"({"product":"A","your_string":"@TOKEN@","unique_id":"1"})",
                           R"({"product":"B","your_string":"@TOKEN@","unique_id":"2"})"});
        const auto service = makeService(device.port());
        connect(service.get(), &IDeviceDiscoveryService::devicesChanged, service.get(),
                [&service]() { service->stop(); });

        service->start({});

        QTRY_VERIFY(!service->isSearching());
        QCOMPARE(service->devices().size(), 1);
    }

    void testStart_again_beginsAfreshWithAnotherToken()
    {
        FakeIdentDevice device;
        const auto service = makeService(device.port());
        service->start({});
        QTRY_COMPARE(service->devices().size(), 1);

        service->start({});

        QVERIFY(service->devices().isEmpty());
        QTRY_COMPARE(service->devices().size(), 1);
        QCOMPARE(device.requests().size(), 2);
        QVERIFY(device.requests().at(0) != device.requests().at(1));
    }
};

QTEST_GUILESS_MAIN(TestDeviceDiscoveryService)
#include "test_devicediscoveryservice.moc"
