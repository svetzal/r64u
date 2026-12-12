/**
 * @file test_playbackcore.cpp
 * @brief Unit tests for the playback modes.
 */

#include "core/playbackcore.h"

#include <QtTest>

using playbackcore::Mode;

class TestPlaybackCore : public QObject
{
    Q_OBJECT

private slots:
    void testSmooth_delaysPictureAsMuchAsSound()
    {
        const auto timing = playbackcore::timing(Mode::Smooth);

        QCOMPARE(timing.videoDelayMs, timing.audioDelayMs());
        QVERIFY(timing.reserveMs >= 124 + 50);  // longest measured pause, and a margin
    }

    void testLowLatency_showsFramesAtOnceAndHoldsLittleSound()
    {
        const auto timing = playbackcore::timing(Mode::LowLatency);

        QCOMPARE(timing.videoDelayMs, 0);
        QVERIFY(timing.audioDelayMs() <= 80);
    }

    void testModeFromInt_restoresWhatWasSavedAndDefaultsToSmooth()
    {
        QCOMPARE(playbackcore::modeFromInt(static_cast<int>(Mode::LowLatency)), Mode::LowLatency);
        QCOMPARE(playbackcore::modeFromInt(static_cast<int>(Mode::Smooth)), Mode::Smooth);
        QCOMPARE(playbackcore::modeFromInt(-1), Mode::Smooth);
        QCOMPARE(playbackcore::modeFromInt(7), Mode::Smooth);
    }

    void testBytesToQueue_fillsUpToTheWantedAmount()
    {
        QCOMPARE(playbackcore::bytesToQueue(800, 800, 300), qint64(300));  // empty
        QCOMPARE(playbackcore::bytesToQueue(800, 600, 300), qint64(100));  // partly filled
        QCOMPARE(playbackcore::bytesToQueue(800, 500, 300), qint64(0));    // just enough
        QCOMPARE(playbackcore::bytesToQueue(800, 100, 300), qint64(0));    // too much already
        QCOMPARE(playbackcore::bytesToQueue(800, 100, 800), qint64(100));  // all of it wanted
    }

    void testBytesToQueue_outputThatCannotTell_getsWhatItAsksFor()
    {
        QCOMPARE(playbackcore::bytesToQueue(800, 0, 300), qint64(800));
    }
};

QTEST_MAIN(TestPlaybackCore)
#include "test_playbackcore.moc"
