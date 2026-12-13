/**
 * @file test_devicediscoverycore.cpp
 * @brief Unit tests for the ident service's requests, replies and de-duplication.
 */

#include "core/devicediscoverycore.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using namespace devicediscoverycore;

namespace {

const QByteArray Token = QByteArrayLiteral("tok123");
const QHostAddress Sender(QStringLiteral("192.168.1.64"));

/// A reply as a C64 Ultimate with firmware 1.2.1 sends it.
QByteArray realReply()
{
    return R"({ "product" : "C64 Ultimate (V1.50) 1.2.1", "firmware_version" : "1.2.1",)"
           R"("fpga_version" : "126", "core_version" : "1.50",)"
           R"("hostname" : "C64-Ultimate-464436",)"
           R"("menu_header" : "*** C64 Ultimate (V1.50) 1.2.1 ***",)"
           R"("your_string" : "tok123", "unique_id" : "633661" })";
}

DiscoveredDevice deviceAt(const QString &uniqueId, const QString &address)
{
    DiscoveredDevice device;
    device.uniqueId = uniqueId;
    device.product = QStringLiteral("Ultimate 64");
    device.addresses = QStringList{address};
    return device;
}

}  // namespace

class TestDeviceDiscoveryCore : public QObject
{
    Q_OBJECT

private slots:
    // === Request ===

    void testBuildRequest_isJsonFollowedByTheToken()
    {
        QCOMPARE(buildRequest(Token), QByteArray("jsontok123"));
    }

    void testBuildRequest_cutsATokenTheDeviceWouldNotRepeatWhole()
    {
        QCOMPARE(buildRequest(QByteArray(40, 'x')), QByteArray("json") + QByteArray(32, 'x'));
    }

    // === Replies ===

    void testParseReply_readsARealReply()
    {
        const auto device = parseReply(realReply(), Sender, Token);

        QVERIFY(device.has_value());
        QCOMPARE(device->product, QStringLiteral("C64 Ultimate (V1.50) 1.2.1"));
        QCOMPARE(device->firmwareVersion, QStringLiteral("1.2.1"));
        QCOMPARE(device->coreVersion, QStringLiteral("1.50"));
        QCOMPARE(device->hostname, QStringLiteral("C64-Ultimate-464436"));
        QCOMPARE(device->uniqueId, QStringLiteral("633661"));
        QVERIFY(!device->passwordProtected);
        QCOMPARE(device->addresses, QStringList{QStringLiteral("192.168.1.64")});
    }

    void testParseReply_withoutOptionalFields_leavesThemEmpty()
    {
        const auto device =
            parseReply(R"({"product":"1541 Ultimate II+","your_string":"tok123"})", Sender, Token);

        QVERIFY(device.has_value());
        QCOMPARE(device->product, QStringLiteral("1541 Ultimate II+"));
        QVERIFY(device->uniqueId.isEmpty());
        QVERIFY(device->coreVersion.isEmpty());
        QVERIFY(device->hostname.isEmpty());
        QVERIFY(!device->passwordProtected);
    }

    void testParseReply_notesThatAPasswordIsNeeded()
    {
        const auto device = parseReply(
            R"({"product":"Ultimate 64","your_string":"tok123","password_protected":true})", Sender,
            Token);

        QVERIFY(device.has_value());
        QVERIFY(device->passwordProtected);
    }

    void testParseReply_ignoresFieldsOfTheWrongType()
    {
        const auto device = parseReply(
            R"({"product":"Ultimate 64","your_string":"tok123","unique_id":42,"hostname":["a"],)"
            R"("firmware_version":{"a":1},"password_protected":"yes"})",
            Sender, Token);

        QVERIFY(device.has_value());
        QVERIFY(device->uniqueId.isEmpty());
        QVERIFY(device->hostname.isEmpty());
        QVERIFY(device->firmwareVersion.isEmpty());
        QVERIFY(!device->passwordProtected);
    }

    void testParseReply_rejects_data()
    {
        QTest::addColumn<QByteArray>("datagram");

        QTest::newRow("empty") << QByteArray();
        QTest::newRow("not JSON") << QByteArray("\x00\xff\x7f garbage", 11);
        QTest::newRow("cut short") << realReply().left(80);
        QTest::newRow("array") << QByteArray(R"(["tok123"])");
        QTest::newRow("another token")
            << QByteArray(R"({"product":"Ultimate 64","your_string":"tok124"})");
        QTest::newRow("no token") << QByteArray(R"({"product":"Ultimate 64"})");
        QTest::newRow("token of another type")
            << QByteArray(R"({"product":"Ultimate 64","your_string":123})");
        QTest::newRow("no product") << QByteArray(R"({"your_string":"tok123"})");
        QTest::newRow("product of only control characters")
            << QByteArray(R"({"product":"\u0000\u001b","your_string":"tok123"})");
        QTest::newRow("too large") << QByteArray(realReply() + QByteArray(MaxReplySize, ' '));
    }

    void testParseReply_rejects()
    {
        QFETCH(QByteArray, datagram);

        QVERIFY(!parseReply(datagram, Sender, Token).has_value());
    }

    void testParseReply_withoutATokenToExpect_rejectsEverything()
    {
        QVERIFY(
            !parseReply(R"({"product":"Ultimate 64","your_string":""})", Sender, {}).has_value());
    }

    void testParseReply_makesTextSafeToShow()
    {
        const QChar bell(0x07);
        const QChar escape(0x1b);
        const QChar rightToLeft(0x202e);
        const QChar lineSeparator(0x2028);
        const QJsonObject reply{
            {"product", QString("Ultimate\n%1 64").arg(bell)},
            {"hostname",
             QString("a%1b%2[31m  c%3d").arg(rightToLeft).arg(escape).arg(lineSeparator)},
            {"your_string", QString(Token)},
        };

        const auto device = parseReply(QJsonDocument(reply).toJson(), Sender, Token);

        QVERIFY(device.has_value());
        QCOMPARE(device->product, QStringLiteral("Ultimate 64"));
        QCOMPARE(device->hostname, QStringLiteral("a b [31m c d"));
    }

    void testParseReply_limitsTheLengthOfText()
    {
        const auto device =
            parseReply(R"({"product":"Ultimate 64","your_string":"tok123","hostname":")" +
                           QByteArray(1000, 'x') + R"("})",
                       Sender, Token);

        QVERIFY(device.has_value());
        QCOMPARE(device->hostname.size(), MaxFieldLength);
    }

    void testParseReply_givesAnIpv4MappedSenderItsPlainAddress()
    {
        const auto device =
            parseReply(realReply(), QHostAddress(QStringLiteral("::ffff:192.168.1.64")), Token);

        QVERIFY(device.has_value());
        QCOMPARE(device->addresses, QStringList{QStringLiteral("192.168.1.64")});
    }

    void testParseReply_rejectsASenderWithoutAnIpv4Address()
    {
        QVERIFY(
            !parseReply(realReply(), QHostAddress(QStringLiteral("fe80::1")), Token).has_value());
        QVERIFY(!parseReply(realReply(), QHostAddress(), Token).has_value());
    }

    // === De-duplication ===

    void testMerge_sameReplyTwice_isOneDevice()
    {
        QList<DiscoveredDevice> devices;
        const DiscoveredDevice device = deviceAt("633661", "192.168.1.64");

        QCOMPARE(merge(devices, device), MergeResult::Added);
        QCOMPARE(merge(devices, device), MergeResult::Unchanged);

        QCOMPARE(devices.size(), 1);
    }

    void testMerge_sameIdAtTwoAddresses_isOneDeviceWithBoth()
    {
        QList<DiscoveredDevice> devices;

        QCOMPARE(merge(devices, deviceAt("633661", "192.168.1.64")), MergeResult::Added);
        QCOMPARE(merge(devices, deviceAt("633661", "192.168.1.65")), MergeResult::Updated);
        QCOMPARE(merge(devices, deviceAt("633661", "192.168.1.64")), MergeResult::Unchanged);

        QCOMPARE(devices.size(), 1);
        QCOMPARE(devices.first().addresses, QStringList({"192.168.1.64", "192.168.1.65"}));
    }

    void testMerge_withoutIds_goesByAddress()
    {
        QList<DiscoveredDevice> devices;

        QCOMPARE(merge(devices, deviceAt({}, "192.168.1.64")), MergeResult::Added);
        QCOMPARE(merge(devices, deviceAt({}, "192.168.1.64")), MergeResult::Unchanged);
        QCOMPARE(merge(devices, deviceAt({}, "192.168.1.65")), MergeResult::Added);

        QCOMPARE(devices.size(), 2);
    }

    void testMerge_differentIdsFromOneAddress_areDifferentDevices()
    {
        QList<DiscoveredDevice> devices;

        merge(devices, deviceAt("633661", "192.168.1.64"));
        merge(devices, deviceAt("38C1BA", "192.168.1.64"));

        QCOMPARE(devices.size(), 2);
    }

    void testMerge_keepsTheOrderDevicesWereFoundIn()
    {
        QList<DiscoveredDevice> devices;
        merge(devices, deviceAt("1", "192.168.1.1"));
        merge(devices, deviceAt("2", "192.168.1.2"));
        merge(devices, deviceAt("1", "192.168.1.3"));

        QCOMPARE(devices.at(0).uniqueId, QStringLiteral("1"));
        QCOMPARE(devices.at(1).uniqueId, QStringLiteral("2"));
    }

    void testMerge_aFloodOfReplies_isCapped()
    {
        QList<DiscoveredDevice> devices;
        for (int i = 0; i < 1000; ++i) {
            merge(devices, deviceAt(QString::number(i), "192.168.1.64"));
            merge(devices, deviceAt("0", QHostAddress(quint32(0x0A000000 + i)).toString()));
        }

        QCOMPARE(devices.size(), MaxDevices);
        QCOMPARE(devices.first().addresses.size(), MaxAddressesPerDevice);
    }

    // === Finding the device again ===

    void testFindByUniqueId()
    {
        const QList<DiscoveredDevice> devices{deviceAt({}, "192.168.1.1"),
                                              deviceAt("633661", "192.168.1.2")};

        QCOMPARE(findByUniqueId(devices, "633661").value_or(DiscoveredDevice()), devices.at(1));
        QVERIFY(!findByUniqueId(devices, "38C1BA").has_value());
        QVERIFY(!findByUniqueId(devices, QString()).has_value());
    }

    void testAnswersAtAnyOf()
    {
        DiscoveredDevice device = deviceAt("633661", "192.168.1.2");
        device.addresses << "192.168.1.3";

        QVERIFY(answersAtAnyOf(device, {"10.0.0.1", "192.168.1.3"}));
        QVERIFY(!answersAtAnyOf(device, {"10.0.0.1"}));
        QVERIFY(!answersAtAnyOf(device, {}));
    }

    // === Showing it ===

    void testProductName_leavesOutTheVersions_data()
    {
        QTest::addColumn<QString>("product");
        QTest::addColumn<QString>("firmware");
        QTest::addColumn<QString>("core");
        QTest::addColumn<QString>("expected");

        QTest::newRow("both") << "C64 Ultimate (V1.50) 1.2.1" << "1.2.1" << "1.50"
                              << "C64 Ultimate";
        QTest::newRow("cartridge") << "1541 Ultimate II+ 3.11" << "3.11" << ""
                                   << "1541 Ultimate II+";
        QTest::newRow("neither in the title") << "Ultimate 64" << "3.11" << "1.45" << "Ultimate 64";
        QTest::newRow("versions unknown")
            << "C64 Ultimate (V1.50) 1.2.1" << "" << "" << "C64 Ultimate (V1.50) 1.2.1";
        QTest::newRow("nothing but the version") << "3.11" << "3.11" << "" << "3.11";
    }

    void testProductName_leavesOutTheVersions()
    {
        QFETCH(QString, product);
        QFETCH(QString, firmware);
        QFETCH(QString, core);
        QFETCH(QString, expected);
        DiscoveredDevice device;
        device.product = product;
        device.firmwareVersion = firmware;
        device.coreVersion = core;

        QCOMPARE(productName(device), expected);
    }

    // === Where to ask ===

    void testBroadcastTargets_everyActiveNetworkAndTheGeneralAddress()
    {
        const QHostAddress wired(QStringLiteral("192.168.1.255"));
        const QHostAddress wifi(QStringLiteral("192.168.2.255"));
        const QHostAddress other(QStringLiteral("10.0.0.255"));
        const QList<LocalAddress> addresses{
            {wired, true, false, true},
            {wifi, true, false, true},
            {wired, true, false, true},           // a second address in the same network
            {other, false, false, true},          // down
            {other, true, true, true},            // loopback
            {other, true, false, false},          // cannot broadcast
            {QHostAddress(), true, false, true},  // point to point
            {QHostAddress("fe80::1"), true, false, true},
        };

        QCOMPARE(broadcastTargets(addresses),
                 QList<QHostAddress>({wired, wifi, QHostAddress(QHostAddress::Broadcast)}));
    }

    void testBroadcastTargets_withoutNetworks_stillTriesTheGeneralAddress()
    {
        QCOMPARE(broadcastTargets({}), QList<QHostAddress>{QHostAddress(QHostAddress::Broadcast)});
    }
};

QTEST_GUILESS_MAIN(TestDeviceDiscoveryCore)
#include "test_devicediscoverycore.moc"
