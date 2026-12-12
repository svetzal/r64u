/**
 * @file test_videoframeplayout.cpp
 * @brief Unit tests for the timing of video frames, in simulated time.
 *
 * The arrival pattern follows a recording made over Wi-Fi: about every 524 ms the
 * Mac leaves the channel, packets pause for up to 124 ms and then come in a burst.
 */

#include "core/playbackcore.h"
#include "core/videoframeplayout.h"

#include <QtTest>

#include <cmath>
#include <functional>

using videostream::FramePlayout;
using videostream::VideoFrame;

namespace {

const double SmoothDelayMs = playbackcore::timing(playbackcore::Mode::Smooth).videoDelayMs;
const double PalPeriodMs = 1000.0 / videostream::PalFrameRate;

/// Whatever would arrive in the last 120 ms of each 524 ms arrives at the end of it.
double channelHopping(double dueMs)
{
    const double period = 524.0;
    const double phase = std::fmod(dueMs, period);
    return phase > period - 120.0 ? dueMs - phase + period : dueMs;
}

double promptly(double dueMs)
{
    return dueMs;
}

VideoFrame frameNumber(int number, int height = videostream::PalHeight)
{
    // The data names the frame even where the 16-bit number has wrapped around
    return {QByteArray::number(number), static_cast<quint16>(number), height};
}

struct Shown
{
    int frame;
    double sentMs;
    double shownMs;

    [[nodiscard]] double delayMs() const { return shownMs - sentMs; }
};

/// Describes a stream, and shows it on a display that looks every millisecond.
struct Simulation
{
    int height = videostream::PalHeight;
    double periodMs = PalPeriodMs;
    int firstFrame = 0;
    std::function<double(double)> arrivalMs = channelHopping;
    std::function<bool(int)> isLost = [](int) { return false; };
    std::function<void(double)> everyMs = [](double) {};

    QList<Shown> run(FramePlayout &playout, double seconds) const
    {
        QList<Shown> shown;
        int next = 0;
        for (int now = 1; now <= static_cast<int>(seconds * 1000.0); ++now) {
            everyMs(now);
            for (; arrivalMs((next + 1) * periodMs) <= now; ++next) {
                if (isLost(next)) {
                    continue;
                }
                playout.push(frameNumber(firstFrame + next, height), now);
                take(playout, now, shown);
            }
            take(playout, now, shown);
        }
        return shown;
    }

private:
    void take(FramePlayout &playout, double now, QList<Shown> &shown) const
    {
        if (const auto due = playout.nextDueMs(); !due || *due > now) {
            return;
        }
        if (const auto frame = playout.take(now)) {
            const int number = frame->data.toInt();
            shown.append({number, (number - firstFrame + 1) * periodMs, now});
        }
    }
};

double longestGapMs(const QList<Shown> &shown, double afterMs = 0.0)
{
    double longest = 0.0;
    for (qsizetype i = 1; i < shown.size(); ++i) {
        if (shown[i - 1].shownMs >= afterMs) {
            longest = qMax(longest, shown[i].shownMs - shown[i - 1].shownMs);
        }
    }
    return longest;
}

}  // namespace

class TestVideoFramePlayout : public QObject
{
    Q_OBJECT

private slots:
    void testSmooth_channelHopping_showsEveryFrameAtASteadyRate_data()
    {
        QTest::addColumn<int>("height");
        QTest::addColumn<double>("frameRate");
        QTest::newRow("PAL") << videostream::PalHeight << videostream::PalFrameRate;
        QTest::newRow("NTSC") << videostream::NtscHeight << videostream::NtscFrameRate;
        QTest::newRow("PAL, clocks 500 ppm apart")
            << videostream::PalHeight << videostream::PalFrameRate * 1.0005;
    }

    void testSmooth_channelHopping_showsEveryFrameAtASteadyRate()
    {
        QFETCH(int, height);
        QFETCH(double, frameRate);
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);
        Simulation stream;
        stream.height = height;
        stream.periodMs = 1000.0 / frameRate;

        const auto shown = stream.run(playout, 120.0);

        const double longest = longestGapMs(shown);
        QVERIFY2(longest <= 1.5 * stream.periodMs, qPrintable(QString::number(longest)));
        for (qsizetype i = 0; i < shown.size(); ++i) {
            QCOMPARE(shown[i].frame, static_cast<int>(i));
        }
        QCOMPARE(playout.stats().stutters, quint64(0));
    }

    void testSmooth_delayStaysWhatTheSoundHas()
    {
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);
        Simulation stream;
        stream.periodMs = PalPeriodMs * 1.0005;  // drifts by 300 ms in ten minutes

        const auto shown = stream.run(playout, 600.0);

        for (const Shown &frame : shown) {
            // The pauses make the usual arrival some 14 ms later than the sending
            QVERIFY2(frame.delayMs() >= SmoothDelayMs - 5.0 &&
                         frame.delayMs() <= SmoothDelayMs + 25.0,
                     qPrintable(QString::number(frame.delayMs())));
        }
    }

    void testLowLatency_addsNoDelay()
    {
        FramePlayout playout;
        Simulation stream;

        const auto shown = stream.run(playout, 60.0);

        QVERIFY(shown.size() > 2900);
        for (const Shown &frame : shown) {
            const double arrival = std::ceil(channelHopping(frame.sentMs));
            QCOMPARE(frame.shownMs, arrival);
        }
    }

    void testFrameNumbers_wrapAroundUnnoticed()
    {
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);
        Simulation stream;
        stream.firstFrame = 0xFFFF - 100;

        const auto shown = stream.run(playout, 10.0);

        QVERIFY(shown.last().frame > 0xFFFF);
        QVERIFY(longestGapMs(shown) <= 1.5 * PalPeriodMs);
    }

    void testMissingFrame_leavesTheOthersOnTime()
    {
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);
        Simulation stream;
        stream.arrivalMs = promptly;
        stream.isLost = [](int frame) { return frame == 100; };

        const auto shown = stream.run(playout, 5.0);

        QVERIFY(longestGapMs(shown) <= (2.0 * PalPeriodMs) + 1.0);
        for (const Shown &frame : shown) {
            QVERIFY(qAbs(frame.delayMs() - SmoothDelayMs) <= 1.5);
        }
    }

    void testOvertakenAndRepeatedFrames_areIgnored()
    {
        FramePlayout playout;
        QList<int> shown;
        for (const int number : {1, 2, 2, 4, 3, 5}) {
            playout.push(frameNumber(number), number * 20.0);
            if (const auto frame = playout.take(number * 20.0)) {
                shown.append(frame->number);
            }
        }

        QCOMPARE(shown, (QList<int>{1, 2, 4, 5}));
    }

    void testLateDisplay_skipsToTheLatestDueFrame()
    {
        FramePlayout playout;
        playout.setDelay(100.0);
        for (int i = 0; i < 10; ++i) {
            playout.push(frameNumber(i), i * PalPeriodMs);
        }
        QVERIFY(!playout.take(99.0));

        const auto frame = playout.take(100.0 + (3.5 * PalPeriodMs));

        QVERIFY(frame.has_value());
        QCOMPARE(frame->number, quint16(3));
        QCOMPARE(playout.stats().waitingFrames, 6);
        QVERIFY(qAbs(playout.nextDueMs().value() - (100.0 + (4 * PalPeriodMs))) < 0.5);
    }

    void testNobodyShowing_queueStaysBounded()
    {
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);

        for (int i = 0; i < 1000; ++i) {
            playout.push(frameNumber(i), i * PalPeriodMs);
            QVERIFY(playout.stats().waitingFrames <=
                    static_cast<int>(FramePlayout::MaxWaitingFrames));
        }
    }

    void testDeviceRestarts_playsTheNewStream_data()
    {
        QTest::addColumn<int>("secondHeight");
        QTest::addColumn<int>("secondStart");
        QTest::addColumn<double>("pauseMs");
        QTest::newRow("numbers start again") << videostream::PalHeight << 0 << 40.0;
        QTest::newRow("numbers jump ahead") << videostream::PalHeight << 30000 << 40.0;
        QTest::newRow("same numbers after a long pause") << videostream::PalHeight << 1100 << 5e3;
        QTest::newRow("another video standard") << videostream::NtscHeight << 1100 << 40.0;
    }

    void testDeviceRestarts_playsTheNewStream()
    {
        QFETCH(int, secondHeight);
        QFETCH(int, secondStart);
        QFETCH(double, pauseMs);
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);
        double now = 0.0;
        for (int i = 1000; i < 1100; ++i, now += PalPeriodMs) {
            playout.push(frameNumber(i), now);
            static_cast<void>(playout.take(now));
        }
        now += pauseMs;

        playout.push(frameNumber(secondStart, secondHeight), now);

        QCOMPARE(playout.stats().waitingFrames, 1);
        QCOMPARE(playout.nextDueMs().value(), now + SmoothDelayMs);
        QCOMPARE(playout.take(now + SmoothDelayMs).value().height, secondHeight);
    }

    void testSwitchToLowLatency_showsTheLatestFrameAtOnce()
    {
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);
        Simulation stream;
        stream.arrivalMs = promptly;
        stream.everyMs = [&playout](double now) {
            if (now == 5000.0) {
                playout.setDelay(0.0);
            }
        };

        const auto shown = stream.run(playout, 10.0);

        for (const Shown &frame : shown) {
            if (frame.shownMs > 5001.0) {
                QVERIFY(frame.delayMs() <= 1.0);
            }
        }
        QVERIFY(longestGapMs(shown) <= 1.5 * PalPeriodMs);
        QCOMPARE(playout.stats().stutters, quint64(0));
    }

    void testSwitchToSmooth_pausesOnceForTheDelayAndIsSteadyFromThenOn()
    {
        FramePlayout playout;
        Simulation stream;
        stream.everyMs = [&playout](double now) {
            if (now == 5000.0) {
                playout.setDelay(SmoothDelayMs);
            }
        };

        const auto shown = stream.run(playout, 30.0);

        const double pause = longestGapMs(shown, 4900.0);
        QVERIFY2(pause <= SmoothDelayMs + 50.0, qPrintable(QString::number(pause)));
        QVERIFY(longestGapMs(shown, 5000.0 + SmoothDelayMs) <= 1.5 * PalPeriodMs);
    }

    void testStutters_countTheFreezesThatCanBeSeen()
    {
        FramePlayout playout;
        Simulation stream;

        stream.run(playout, 52.4);  // 100 pauses, each ended by the frame after it

        QVERIFY2(playout.stats().stutters >= 98 && playout.stats().stutters <= 100,
                 qPrintable(QString::number(playout.stats().stutters)));
    }

    void testReset_forgetsTheStreamButNotTheDelay()
    {
        FramePlayout playout;
        playout.setDelay(SmoothDelayMs);
        Simulation stream;
        stream.run(playout, 2.0);
        QVERIFY(playout.stats().waitingFrames > 0);

        playout.reset();

        QCOMPARE(playout.stats().waitingFrames, 0);
        QVERIFY(!playout.nextDueMs());
        playout.push(frameNumber(7), 90000.0);
        QCOMPARE(playout.nextDueMs().value(), 90000.0 + SmoothDelayMs);
        QVERIFY(playout.take(90000.0 + SmoothDelayMs));
        QCOMPARE(playout.stats().stutters, quint64(0));
    }
};

QTEST_MAIN(TestVideoFramePlayout)
#include "test_videoframeplayout.moc"
