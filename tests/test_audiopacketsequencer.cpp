/**
 * @file test_audiopacketsequencer.cpp
 * @brief Unit tests for audio packet ordering, duplicates, loss fill and counter restarts.
 */

#include "core/audiopacketsequencer.h"
#include "core/audiostreamcore.h"

#include <QtEndian>
#include <QtTest>

using audiostream::PacketSequencer;
using audiostream::PayloadSize;
using audiostream::SamplesPerPacket;

namespace {

/// A packet in which every sample has the same value.
QByteArray packetOf(qint16 value)
{
    QByteArray payload(PayloadSize, '\0');
    for (qsizetype i = 0; i < payload.size(); i += 2) {
        qToLittleEndian(value, payload.data() + i);
    }
    return payload;
}

qint16 leftSample(const QByteArray &samples, qsizetype frame)
{
    return qFromLittleEndian<qint16>(samples.constData() + (frame * audiostream::BytesPerSample));
}

int largestJump(const QByteArray &samples)
{
    int largest = 0;
    for (qsizetype i = 1; i < samples.size() / audiostream::BytesPerSample; ++i) {
        largest = qMax(largest, qAbs(leftSample(samples, i) - leftSample(samples, i - 1)));
    }
    return largest;
}

}  // namespace

class TestAudioPacketSequencer : public QObject
{
    Q_OBJECT

private:
    /// Pushes packets whose samples equal their number and returns all audio passed on.
    static QByteArray pushAll(PacketSequencer &sequencer, const QList<int> &numbers, int *lost)
    {
        QByteArray audio;
        for (const int number : numbers) {
            const auto output =
                sequencer.push(static_cast<quint16>(number), packetOf(static_cast<qint16>(number)));
            audio += output.samples;
            *lost += output.packetsLost;
        }
        return audio;
    }

private slots:
    void testInOrder_passesEachPacketOnAtOnce()
    {
        PacketSequencer sequencer;

        for (qint16 i = 100; i < 110; ++i) {
            const auto output = sequencer.push(static_cast<quint16>(i), packetOf(i));
            QCOMPARE(output.samples, packetOf(i));
            QCOMPARE(output.packetsLost, 0);
        }
    }

    void testSwappedPackets_arePutInOrder()
    {
        PacketSequencer sequencer;
        int lost = 0;

        const QByteArray audio = pushAll(sequencer, {1, 3, 4, 2, 5}, &lost);

        QCOMPARE(audio, packetOf(1) + packetOf(2) + packetOf(3) + packetOf(4) + packetOf(5));
        QCOMPARE(lost, 0);
    }

    void testDuplicate_isDropped()
    {
        PacketSequencer sequencer;
        int lost = 0;

        const QByteArray audio = pushAll(sequencer, {1, 2, 2, 1, 4, 4, 3}, &lost);

        QCOMPARE(audio, packetOf(1) + packetOf(2) + packetOf(3) + packetOf(4));
        QCOMPARE(lost, 0);
    }

    void testWraparound_isContinuous()
    {
        PacketSequencer sequencer;

        QCOMPARE(sequencer.push(0xFFFE, packetOf(1)).samples, packetOf(1));
        QVERIFY(sequencer.push(0, packetOf(3)).samples.isEmpty());  // arrives early
        QCOMPARE(sequencer.push(0xFFFF, packetOf(2)).samples, packetOf(2) + packetOf(3));
        QCOMPARE(sequencer.push(1, packetOf(4)).samples, packetOf(4));
    }

    void testLostPackets_areFilledToKeepTiming()
    {
        PacketSequencer sequencer;
        int lost = 0;

        const QByteArray audio = pushAll(sequencer, {1, 2, 5, 6, 7, 8}, &lost);

        QCOMPARE(lost, 2);
        QCOMPARE(audio.size(), 8 * PayloadSize);
        QCOMPARE(audio.right(4 * PayloadSize),
                 packetOf(5) + packetOf(6) + packetOf(7) + packetOf(8));
    }

    void testFill_fadesInsteadOfClicking()
    {
        PacketSequencer sequencer;
        QByteArray audio = sequencer.push(1, packetOf(20000)).samples;
        for (quint16 i = 3; i < 8; ++i) {
            audio += sequencer.push(i, packetOf(-20000)).samples;
        }

        // The fill runs from 20000 through silence to -20000
        QCOMPARE(audio.size(), 7 * PayloadSize);
        QVERIFY2(largestJump(audio) < 500, qPrintable(QString::number(largestJump(audio))));
        QVERIFY(qAbs(leftSample(audio, SamplesPerPacket + (SamplesPerPacket / 2))) < 500);
    }

    void testLongLoss_isCountedInFullButFilledOnlyToTheLimit()
    {
        PacketSequencer sequencer;
        int lost = 0;

        const QByteArray audio = pushAll(sequencer, {1, 502}, &lost);

        QCOMPARE(lost, 500);
        QCOMPARE(audio.size(), (2 + PacketSequencer::MaxFilledPackets) * PayloadSize);
    }

    void testPacketArrivingAfterItWasGivenUp_isDropped()
    {
        PacketSequencer sequencer;
        int lost = 0;
        pushAll(sequencer, {1, 3, 4, 5, 6}, &lost);

        QVERIFY(sequencer.push(2, packetOf(2)).samples.isEmpty());
        QCOMPARE(sequencer.push(7, packetOf(7)).samples, packetOf(7));
    }

    void testCounterRestart_continuesWithoutCountingLoss_data()
    {
        QTest::addColumn<int>("before");
        QTest::addColumn<int>("after");
        QTest::newRow("to zero from far") << 30000 << 0;
        QTest::newRow("to zero from nearby") << 500 << 0;
        QTest::newRow("far ahead") << 5 << 20000;
    }

    void testCounterRestart_continuesWithoutCountingLoss()
    {
        QFETCH(int, before);
        QFETCH(int, after);
        PacketSequencer sequencer;
        QByteArray audio = sequencer.push(static_cast<quint16>(before), packetOf(20000)).samples;

        const auto output = sequencer.push(static_cast<quint16>(after), packetOf(-20000));
        audio += output.samples;

        QCOMPARE(output.packetsLost, 0);
        QVERIFY(output.samples.endsWith(packetOf(-20000)));
        QVERIFY(largestJump(audio) < 500);
        QCOMPARE(sequencer.push(static_cast<quint16>(after + 1), packetOf(7)).samples, packetOf(7));
    }

    void testReset_startsAtAnyNumber()
    {
        PacketSequencer sequencer;
        int lost = 0;
        pushAll(sequencer, {10, 12}, &lost);  // 12 is still waiting for 11

        sequencer.reset();

        const auto output = sequencer.push(14, packetOf(14));
        QCOMPARE(output.samples, packetOf(14));
        QCOMPARE(output.packetsLost, 0);
    }
};

QTEST_MAIN(TestAudioPacketSequencer)
#include "test_audiopacketsequencer.moc"
