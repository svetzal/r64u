/**
 * @file test_streamadvicecore.cpp
 * @brief Unit tests for the wording of stream failures.
 */

#include "core/streamadvicecore.h"

#include <QtTest>

class TestStreamAdviceCore : public QObject
{
    Q_OBJECT

private slots:
    void explainStartFailure_hostResolveError_advisesTurningOffWifi()
    {
        const QString text =
            streamadvicecore::explainStartFailure(QStringLiteral("Network Host Resolve Error"));
        QVERIFY2(text.contains(QStringLiteral("could not find this computer")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("Turn off Wi-Fi on the device")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("wired address")), qPrintable(text));
    }

    void explainStartFailure_noWiredLink_asksForACable_data()
    {
        QTest::addColumn<QString>("deviceError");
        QTest::newRow("newer firmware")
            << QStringLiteral("Wired Ethernet link is down or has no IP address");
        QTest::newRow("older firmware") << QStringLiteral("No Operational Network Interface");
        QTest::newRow("other capitals") << QStringLiteral("NO OPERATIONAL NETWORK INTERFACE");
        QTest::newRow("among others")
            << QStringLiteral("Stream 0; No Operational Network Interface");
    }

    void explainStartFailure_noWiredLink_asksForACable()
    {
        QFETCH(QString, deviceError);
        const QString text = streamadvicecore::explainStartFailure(deviceError);
        QVERIFY2(text.contains(QStringLiteral("Ethernet cable")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("Wi-Fi cannot")), qPrintable(text));
    }

    void explainStartFailure_anythingElse_passesOnTheDevicesWords()
    {
        const QString text =
            streamadvicecore::explainStartFailure(QStringLiteral("Stream 100% broken: %2"));
        QVERIFY2(text.endsWith(QStringLiteral(": Stream 100% broken: %2")), qPrintable(text));
        QVERIFY(!text.contains(QStringLiteral("Wi-Fi")));
    }

    void explainMissingVideo_pointsAtTheNetworkAndNotAtWifi()
    {
        const QString text = streamadvicecore::explainMissingVideo(21000);
        QVERIFY2(text.contains(QStringLiteral("no video arrived")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("firewall")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("21000")), qPrintable(text));
        QVERIFY(!text.contains(QStringLiteral("Wi-Fi")));
    }
};

QTEST_MAIN(TestStreamAdviceCore)
#include "test_streamadvicecore.moc"
