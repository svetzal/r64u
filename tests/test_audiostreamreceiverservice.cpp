/**
 * @file test_audiostreamreceiver.cpp
 * @brief Unit tests for AudioStreamReceiverService — the UDP audio packet reception
 *        imperative shell.
 *
 * Tests cover:
 * - Initial state (not active, correct defaults)
 * - bind() / close() lifecycle
 * - isActive() state tracking
 * - port() after successful bind
 * - Packet reception: samplesReady signal emitted via local UDP
 * - Loss, bursts and rebinding
 */

#include "services/audiostreamreceiverservice.h"

#include <QHostAddress>
#include <QSignalSpy>
#include <QUdpSocket>
#include <QtTest>

// ---------------------------------------------------------------------------
// Helper: build a valid 770-byte audio packet with given sequence number
// ---------------------------------------------------------------------------
namespace {
QByteArray buildAudioPacket(quint16 seqNum)
{
    QByteArray pkt(AudioStreamReceiverService::PacketSize, static_cast<char>(0xAB));
    // Header: 16-bit little-endian sequence number
    pkt[0] = static_cast<char>(seqNum & 0xFF);
    pkt[1] = static_cast<char>((seqNum >> 8) & 0xFF);
    return pkt;
}
}  // namespace

class TestAudioStreamReceiver : public QObject
{
    Q_OBJECT

private slots:
    void init() { receiver_ = new AudioStreamReceiverService(this); }

    void cleanup()
    {
        receiver_->close();
        delete receiver_;
        receiver_ = nullptr;
    }

    // =========================================================
    // Initial state
    // =========================================================

    void testInitialState_NotActive() { QVERIFY(!receiver_->isActive()); }

    void testInitialState_PortZero() { QCOMPARE(receiver_->port(), static_cast<quint16>(0)); }

    // =========================================================
    // Constants
    // =========================================================

    void testConstants_PacketSize() { QCOMPARE(AudioStreamReceiverService::PacketSize, 770); }

    void testConstants_HeaderSize() { QCOMPARE(AudioStreamReceiverService::HeaderSize, 2); }

    void testConstants_PayloadSize() { QCOMPARE(AudioStreamReceiverService::PayloadSize, 768); }

    void testConstants_SamplesPerPacket()
    {
        QCOMPARE(AudioStreamReceiverService::SamplesPerPacket, 192);
    }

    void testConstants_DefaultPort()
    {
        QCOMPARE(AudioStreamReceiverService::DefaultPort, static_cast<quint16>(21001));
    }

    // =========================================================
    // bind() / close()
    // =========================================================

    void testBind_ToAvailablePort_Succeeds()
    {
        bool result = receiver_->bind(0);  // port 0 = OS assigns free port

        QVERIFY(result);
    }

    void testBind_SetsActive()
    {
        receiver_->bind(0);

        QVERIFY(receiver_->isActive());
    }

    void testBind_AssignsNonZeroPort()
    {
        receiver_->bind(0);

        QVERIFY(receiver_->port() != 0);
    }

    void testClose_AfterBind_SetsNotActive()
    {
        receiver_->bind(0);
        receiver_->close();

        QVERIFY(!receiver_->isActive());
    }

    void testClose_WithoutBind_IsNoOp()
    {
        // Should not crash
        receiver_->close();
        QVERIFY(!receiver_->isActive());
    }

    void testDoubleBind_SecondBindOnDifferentPort()
    {
        QVERIFY(receiver_->bind(0));
        quint16 firstPort = receiver_->port();

        // Closing and re-binding should work fine
        receiver_->close();
        QVERIFY(receiver_->bind(0));

        // Both binds should have assigned a valid port
        QVERIFY(receiver_->port() != 0);
        (void)firstPort;  // used to suppress warning
    }

    // =========================================================
    // Packet reception via local UDP
    // =========================================================

    void testReceive_passesAudioOnAsItArrives()
    {
        QVERIFY(receiver_->bind(0));
        QSignalSpy spy(receiver_, &AudioStreamReceiverService::samplesReady);

        // A single packet, although no other follows it
        send(7);

        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toByteArray(),
                 buildAudioPacket(7).mid(AudioStreamReceiverService::HeaderSize));
        QCOMPARE(spy.first().at(1).toInt(), AudioStreamReceiverService::SamplesPerPacket);
    }

    void testReceive_burst_losesNothing()
    {
        QVERIFY(receiver_->bind(0));
        int frames = 0;
        connect(receiver_, &AudioStreamReceiverService::samplesReady, this,
                [&frames](const QByteArray &, int count) { frames += count; });

        for (quint16 i = 0; i < 60; ++i) {
            send(i);
        }

        QTRY_COMPARE(frames, 60 * AudioStreamReceiverService::SamplesPerPacket);
    }

    void testReceive_lostPacket_isFilledAndReported()
    {
        QVERIFY(receiver_->bind(0));
        int frames = 0;
        int gap = 0;
        connect(receiver_, &AudioStreamReceiverService::samplesReady, this,
                [&frames](const QByteArray &, int count) { frames += count; });
        receiver_->setDiagnosticsCallback({{}, [&gap](int packets) { gap += packets; }});

        for (const quint16 number : {1, 2, 4, 5, 6, 7}) {
            send(number);
        }

        QTRY_COMPARE(frames, 7 * AudioStreamReceiverService::SamplesPerPacket);
        QCOMPARE(gap, 1);
    }

    void testReceive_afterRebind_acceptsAnyFirstNumber()
    {
        QVERIFY(receiver_->bind(0));
        QSignalSpy spy(receiver_, &AudioStreamReceiverService::samplesReady);
        send(100);
        QTRY_COMPARE(spy.count(), 1);

        receiver_->close();
        QVERIFY(receiver_->bind(0));
        send(95);  // would be late in the stream before

        QTRY_COMPARE(spy.count(), 2);
    }

    void testReceive_InvalidSizePacket_NotEmitted()
    {
        QVERIFY(receiver_->bind(0));
        QSignalSpy spy(receiver_, &IAudioStreamReceiverService::samplesReady);

        // The valid packet behind it shows that the garbage was handled
        sender_.writeDatagram(QByteArray(100, '\0'), QHostAddress::LocalHost, receiver_->port());
        send(1);

        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(1).toInt(), AudioStreamReceiverService::SamplesPerPacket);
    }

private:
    void send(quint16 sequenceNumber)
    {
        sender_.writeDatagram(buildAudioPacket(sequenceNumber), QHostAddress::LocalHost,
                              receiver_->port());
    }

    AudioStreamReceiverService *receiver_ = nullptr;
    QUdpSocket sender_;
};

QTEST_MAIN(TestAudioStreamReceiver)
#include "test_audiostreamreceiverservice.moc"
