/**
 * @file test_audioplayoutbuffer.cpp
 * @brief Unit tests for the audio playout reserve, in simulated time.
 *
 * The arrival pattern follows a recording made over Wi-Fi: about every 524 ms the
 * Mac leaves the channel, packets pause for up to 124 ms and then come in a burst.
 */

#include "core/audioplayoutbuffer.h"
#include "core/playbackcore.h"

#include <QtEndian>
#include <QtMath>
#include <QtTest>

#include <cmath>
#include <cstring>
#include <functional>

using audiostream::PlayoutBuffer;

namespace {

constexpr auto Smooth = playbackcore::timing(playbackcore::Mode::Smooth);
constexpr auto LowLatency = playbackcore::timing(playbackcore::Mode::LowLatency);
constexpr int TargetMs = Smooth.reserveMs;  // the default
constexpr int MaxReserveMs = Smooth.maxReserveMs;

constexpr int SinkRate = 48000;
constexpr double ToneHz = 440.0;
constexpr double ToneAmplitude = 12000.0;
/// The steepest step between neighbouring samples of the tone, with room for rounding.
const double MaxToneJump = (ToneAmplitude * 2.0 * M_PI * ToneHz / SinkRate * 1.02) + 2.0;

/// Produces a continuous sine as the C64 would.
class ToneSource
{
public:
    explicit ToneSource(double rate) : rate_(rate) {}

    QByteArray next(int frames)
    {
        QByteArray samples(static_cast<qsizetype>(frames) * 4, '\0');
        for (int i = 0; i < frames; ++i, ++frame_) {
            const auto value = static_cast<qint16>(
                std::lround(ToneAmplitude *
                            std::sin(2.0 * M_PI * ToneHz * static_cast<double>(frame_) / rate_)));
            qToLittleEndian(value, samples.data() + (i * 4));
            qToLittleEndian(value, samples.data() + (i * 4) + 2);
        }
        return samples;
    }

    QByteArray nextMs(double ms) { return next(static_cast<int>(rate_ * ms / 1000.0)); }

private:
    double rate_;
    qint64 frame_ = 0;
};

/// Listens to playback and remembers what matters about it.
class Listener
{
public:
    void hear(const QByteArray &output)
    {
        for (qsizetype i = 0; i + 4 <= output.size(); i += 4) {
            qint16 sample = 0;
            std::memcpy(&sample, output.constData() + i, sizeof(sample));
            largestJump_ = qMax(largestJump_, qAbs(sample - last_));
            silentFrames_ = sample == 0 ? silentFrames_ + 1 : 0;
            longestSilence_ = qMax(longestSilence_, silentFrames_);
            peak_ = qMax(peak_, qAbs(int(sample)));
            last_ = sample;
        }
    }

    void forget()
    {
        const int last = last_;
        *this = Listener();
        last_ = last;
    }

    [[nodiscard]] int largestJump() const { return largestJump_; }
    [[nodiscard]] int peak() const { return peak_; }
    [[nodiscard]] double longestSilenceMs() const { return longestSilence_ * 1000.0 / SinkRate; }

private:
    int last_ = 0;
    int largestJump_ = 0;
    int peak_ = 0;
    int silentFrames_ = 0;
    int longestSilence_ = 0;
};

QByteArray readMs(PlayoutBuffer &buffer, double ms)
{
    QByteArray output(static_cast<qsizetype>(SinkRate * ms / 1000.0) * 4, '\x55');
    buffer.read(output.data(), output.size());
    return output;
}

/// Plays a tone whose packets arrive when @p arrivalMs says, read in 10 ms chunks.
/// @p arrivalMs turns the time at which the C64 sent a packet into that of its arrival.
void simulate(PlayoutBuffer &buffer, double sourceRate, double seconds,
              const std::function<double(double)> &arrivalMs,
              const std::function<void(double, const QByteArray &)> &onOutput)
{
    ToneSource source(sourceRate);
    const double packetMs = 1000.0 * audiostream::SamplesPerPacket / sourceRate;
    qint64 packet = 0;
    for (qint64 chunk = 1; static_cast<double>(chunk) * 10.0 <= seconds * 1000.0; ++chunk) {
        const double nowMs = static_cast<double>(chunk) * 10.0;
        while (arrivalMs(static_cast<double>(packet + 1) * packetMs) <= nowMs) {
            buffer.write(source.next(audiostream::SamplesPerPacket));
            ++packet;
        }
        onOutput(nowMs, readMs(buffer, 10.0));
    }
}

/// Whatever would arrive in the last 120 ms of each 524 ms arrives at the end of it.
double channelHopping(double dueMs)
{
    const double period = 524.0;
    const double phase = std::fmod(dueMs, period);
    return phase > period - 120.0 ? dueMs - phase + period : dueMs;
}

}  // namespace

class TestAudioPlayoutBuffer : public QObject
{
    Q_OBJECT

private slots:
    void testChannelHopping_playsWithoutInterruption()
    {
        PlayoutBuffer buffer;
        buffer.setSourceRate(audiostream::NtscSampleRate);  // one packet per 4.005 ms
        Listener listener;
        int lowest = 1000;
        int highest = 0;

        simulate(buffer, audiostream::NtscSampleRate, 60.0, channelHopping,
                 [&](double nowMs, const QByteArray &output) {
                     listener.hear(output);
                     if (nowMs == 500.0) {
                         listener.forget();  // the initial silence is over
                     } else if (nowMs > 500.0) {
                         lowest = qMin(lowest, buffer.stats().reserveMs);
                         highest = qMax(highest, buffer.stats().reserveMs);
                     }
                 });

        QCOMPARE(buffer.stats().underruns, quint64(0));
        QCOMPARE(buffer.stats().trims, quint64(0));
        QVERIFY2(lowest >= 60, qPrintable(QString::number(lowest)));
        QVERIFY2(highest <= TargetMs + 50, qPrintable(QString::number(highest)));
        QVERIFY(listener.longestSilenceMs() < 1.0);
        QVERIFY2(listener.largestJump() <= MaxToneJump,
                 qPrintable(QString::number(listener.largestJump())));
        QVERIFY(listener.peak() > ToneAmplitude * 0.99);
    }

    void testStalledReader_catchesUpWithoutInterruption()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);
        Listener listener;
        buffer.write(source.nextMs(TargetMs));
        listener.hear(readMs(buffer, 10));

        for (int i = 0; i < 100; ++i) {
            // The sink emptied 60 ms while neither packets nor reads were handled
            listener.hear(readMs(buffer, 60));
            buffer.write(source.nextMs(60));
        }

        QCOMPARE(buffer.stats().underruns, quint64(0));
        QVERIFY(listener.largestJump() <= MaxToneJump);
    }

    void testFill_staysSilentUntilTheReserveIsComplete()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);

        buffer.write(source.nextMs(TargetMs - 5));
        const QByteArray tooEarly = readMs(buffer, 10);
        QVERIFY(!buffer.isPlaying());
        QCOMPARE(tooEarly, QByteArray(tooEarly.size(), '\0'));

        buffer.write(source.nextMs(10));
        const QByteArray ready = readMs(buffer, 10);
        QVERIFY(buffer.isPlaying());
        QVERIFY(ready != QByteArray(ready.size(), '\0'));
        QCOMPARE(buffer.stats().underruns, quint64(0));
    }

    void testUnderrun_fadesOutRefillsAndFadesIn()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);
        Listener listener;
        buffer.write(source.nextMs(TargetMs + 10));
        for (int i = 0; i < 30; ++i) {
            listener.hear(readMs(buffer, 10));
        }
        QCOMPARE(buffer.stats().underruns, quint64(1));  // one, however long it lasts
        QVERIFY(!buffer.isPlaying());

        // Playback must wait for the whole reserve, or the next pause interrupts it again
        buffer.write(source.nextMs(TargetMs - 50));
        listener.hear(readMs(buffer, 10));
        QVERIFY(!buffer.isPlaying());
        QVERIFY(listener.longestSilenceMs() > 50.0);

        buffer.write(source.nextMs(100));
        listener.hear(readMs(buffer, 50));
        QVERIFY(buffer.isPlaying());
        QCOMPARE(buffer.stats().underruns, quint64(1));
        QVERIFY(listener.largestJump() <= MaxToneJump + (ToneAmplitude / 240.0) + 1.0);
    }

    void testClockDrift_reserveStaysNearTargetFor30Minutes_data()
    {
        QTest::addColumn<double>("assumedRate");
        QTest::addColumn<double>("actualRate");
        const double pal = audiostream::PalSampleRate;
        const double ntsc = audiostream::NtscSampleRate;
        QTest::newRow("PAL") << pal << pal;
        QTest::newRow("NTSC") << ntsc << ntsc;
        QTest::newRow("NTSC, crystals 200 ppm apart") << ntsc << ntsc * 1.0002;
        QTest::newRow("NTSC before the format is known") << pal << ntsc;
    }

    void testClockDrift_reserveStaysNearTargetFor30Minutes()
    {
        QFETCH(double, assumedRate);
        QFETCH(double, actualRate);
        // Drift depends only on the ratio of the rates, so a tenth of the audio will do
        constexpr double Scale = 0.1;
        PlayoutBuffer buffer;
        buffer.setSourceRate(assumedRate * Scale);
        buffer.setSinkFormat(static_cast<int>(SinkRate * Scale), 2);
        QByteArray chunk(static_cast<qsizetype>(SinkRate * Scale / 100) * 4, '\0');  // 10 ms
        const QByteArray packet(static_cast<qsizetype>(19) * 4, '\0');
        const double packetSeconds = 19 / (actualRate * Scale);
        qint64 packets = 0;
        int lowest = 1000;
        int highest = 0;

        for (int i = 1; i <= 30 * 60 * 100; ++i) {
            const double now = i / 100.0;
            for (; static_cast<double>(packets + 1) * packetSeconds <= now; ++packets) {
                buffer.write(packet);
            }
            buffer.read(chunk.data(), chunk.size());
            if (now > 1.0) {
                lowest = qMin(lowest, buffer.stats().reserveMs);
                highest = qMax(highest, buffer.stats().reserveMs);
            }
        }

        QCOMPARE(buffer.stats().underruns, quint64(0));
        QCOMPARE(buffer.stats().trims, quint64(0));
        QVERIFY2(lowest >= TargetMs - 50, qPrintable(QString::number(lowest)));
        QVERIFY2(highest <= TargetMs + 30, qPrintable(QString::number(highest)));
    }

    void testExcessiveReserve_isTrimmedWithoutAClick()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);
        Listener listener;
        buffer.write(source.nextMs(TargetMs));
        listener.hear(readMs(buffer, 20));

        buffer.write(source.nextMs(MaxReserveMs));
        for (int i = 0; i < 5; ++i) {
            listener.hear(readMs(buffer, 20));
        }

        QCOMPARE(buffer.stats().trims, quint64(1));
        QCOMPARE(buffer.stats().underruns, quint64(0));
        QVERIFY(buffer.stats().reserveMs <= TargetMs);
        QVERIFY2(listener.largestJump() <= MaxToneJump + (2.0 * ToneAmplitude / 480.0),
                 qPrintable(QString::number(listener.largestJump())));
    }

    void testStart_dropsWhatExceedsTheTarget()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);
        Listener listener;

        // A burst ends the fill. Playing all of it would add to the delay for good.
        buffer.write(source.nextMs(TargetMs + 100));
        listener.hear(readMs(buffer, 10));

        QVERIFY(qAbs(buffer.stats().reserveMs - (TargetMs - 10)) <= 1);
        QCOMPARE(buffer.stats().trims, quint64(0));
        QVERIFY(listener.largestJump() <= MaxToneJump);
    }

    void testLowLatency_promptArrivals_playWithoutInterruption()
    {
        PlayoutBuffer buffer;
        buffer.setReserve(LowLatency.reserveMs, LowLatency.maxReserveMs);
        // The thread also has video to show, so it gets to packets up to 15 ms late
        const auto jittery = [](double dueMs) { return dueMs + std::fmod(dueMs * 7.3, 15.0); };
        int highest = 0;

        simulate(
            buffer, audiostream::PalSampleRate, 60.0, jittery,
            [&](double, const QByteArray &) { highest = qMax(highest, buffer.stats().reserveMs); });

        QCOMPARE(buffer.stats().targetMs, LowLatency.reserveMs);
        QCOMPARE(buffer.stats().underruns, quint64(0));
        QCOMPARE(buffer.stats().trims, quint64(0));
        QVERIFY2(highest <= LowLatency.reserveMs + 20, qPrintable(QString::number(highest)));
    }

    void testLowLatency_channelHopping_fadesRatherThanClicks()
    {
        PlayoutBuffer buffer;
        buffer.setReserve(LowLatency.reserveMs, LowLatency.maxReserveMs);
        Listener listener;
        int highest = 0;

        simulate(buffer, audiostream::PalSampleRate, 20.0, channelHopping,
                 [&](double, const QByteArray &output) {
                     listener.hear(output);
                     highest = qMax(highest, buffer.stats().reserveMs);
                 });

        QVERIFY(buffer.stats().underruns > 0);  // the accepted price of this mode
        QVERIFY(highest <= LowLatency.maxReserveMs);
        QVERIFY2(listener.largestJump() <= MaxToneJump + (2.0 * ToneAmplitude / 240.0),
                 qPrintable(QString::number(listener.largestJump())));
    }

    void testSwitchToLowLatency_skipsAheadWithoutAClick()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);
        Listener listener;
        buffer.write(source.nextMs(TargetMs));
        listener.hear(readMs(buffer, 20));

        buffer.setReserve(LowLatency.reserveMs, LowLatency.maxReserveMs);

        QVERIFY(qAbs(buffer.stats().reserveMs - LowLatency.reserveMs) <= 1);
        listener.hear(readMs(buffer, 20));
        QVERIFY(buffer.isPlaying());
        QCOMPARE(buffer.stats().trims, quint64(0));
        QCOMPARE(buffer.stats().underruns, quint64(0));
        QVERIFY2(listener.largestJump() <= MaxToneJump + (2.0 * ToneAmplitude / 480.0),
                 qPrintable(QString::number(listener.largestJump())));
    }

    void testSwitchToSmooth_fadesOutUntilTheReserveIsComplete()
    {
        PlayoutBuffer buffer;
        buffer.setReserve(LowLatency.reserveMs, LowLatency.maxReserveMs);
        ToneSource source(audiostream::PalSampleRate);
        Listener listener;
        buffer.write(source.nextMs(LowLatency.reserveMs));
        listener.hear(readMs(buffer, 10));
        QVERIFY(buffer.isPlaying());

        buffer.setReserve(Smooth.reserveMs, Smooth.maxReserveMs);
        int silentMs = 0;
        while (!buffer.isPlaying() && silentMs < 1000) {
            listener.hear(readMs(buffer, 10));
            buffer.write(source.nextMs(10));
            silentMs += 10;
        }
        listener.hear(readMs(buffer, 10));

        QVERIFY2(qAbs(silentMs - (Smooth.reserveMs - LowLatency.reserveMs + 10)) <= 20,
                 qPrintable(QString::number(silentMs)));
        QVERIFY(qAbs(buffer.stats().reserveMs - Smooth.reserveMs) <= 11);
        QCOMPARE(buffer.stats().underruns, quint64(0));
        QVERIFY2(listener.largestJump() <= MaxToneJump + (ToneAmplitude / 240.0) + 1.0,
                 qPrintable(QString::number(listener.largestJump())));
    }

    void testSwitchWhileFilling_startsAtTheNewTarget()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);
        buffer.write(source.nextMs(TargetMs - 20));
        readMs(buffer, 10);
        QVERIFY(!buffer.isPlaying());

        buffer.setReserve(LowLatency.reserveMs, LowLatency.maxReserveMs);
        readMs(buffer, 10);

        QVERIFY(buffer.isPlaying());
        QVERIFY(buffer.stats().reserveMs <= LowLatency.reserveMs);
        QCOMPARE(buffer.stats().trims, quint64(0));
    }

    void testNobodyReading_reserveStaysBounded()
    {
        PlayoutBuffer buffer;
        ToneSource source(audiostream::PalSampleRate);

        for (int i = 0; i < 1000; ++i) {
            buffer.write(source.nextMs(10));
            QVERIFY(buffer.stats().reserveMs <= 2 * MaxReserveMs);
        }
    }

    void testOddSizedReads_deliverWholeFramesOfTheSameAudio()
    {
        PlayoutBuffer oddly;
        PlayoutBuffer evenly;
        const QByteArray audio = ToneSource(audiostream::PalSampleRate).nextMs(TargetMs);
        oddly.write(audio);
        evenly.write(audio);

        QByteArray joined;
        for (const int size : {1, 7, 1023, 3, 4, 513, 2049}) {
            QByteArray chunk(size, '\x55');
            const qint64 delivered = oddly.read(chunk.data(), size);
            QCOMPARE(delivered, qint64(size / 4 * 4));
            joined += chunk.first(delivered);
        }

        QByteArray whole(joined.size(), '\0');
        evenly.read(whole.data(), whole.size());
        // The speed is steered per read, so the two may differ by a rounding step
        for (qsizetype i = 0; i < whole.size(); i += 2) {
            qint16 a = 0;
            qint16 b = 0;
            std::memcpy(&a, joined.constData() + i, 2);
            std::memcpy(&b, whole.constData() + i, 2);
            QVERIFY(qAbs(a - b) <= 2);
        }
    }

    void testOtherSinkRate_keepsPitchAndTempo()
    {
        PlayoutBuffer buffer;
        buffer.setSinkFormat(44100, 2);
        buffer.write(ToneSource(audiostream::PalSampleRate).nextMs(TargetMs + 1));

        QByteArray output(44100 / 10 * 4, '\0');  // 100 ms
        buffer.read(output.data(), output.size());

        int risingCrossings = 0;
        qint16 previous = 0;
        for (qsizetype i = 0; i < output.size(); i += 4) {
            qint16 sample = 0;
            std::memcpy(&sample, output.constData() + i, 2);
            risingCrossings += previous <= 0 && sample > 0 ? 1 : 0;
            previous = sample;
        }
        QVERIFY(qAbs(risingCrossings - 44) <= 1);  // 440 Hz for 0.1 s
        QVERIFY(qAbs(buffer.stats().reserveMs - (TargetMs - 100)) <= 2);
    }

    void testMonoSink_mixesBothChannels()
    {
        PlayoutBuffer buffer;
        buffer.setSinkFormat(SinkRate, 1);
        QByteArray audio(static_cast<qsizetype>(48) * TargetMs * 4, '\0');
        for (qsizetype i = 0; i < audio.size(); i += 4) {
            qToLittleEndian<qint16>(1000, audio.data() + i);
            qToLittleEndian<qint16>(3000, audio.data() + i + 2);
        }
        buffer.write(audio);

        QByteArray output(2000, '\0');
        QCOMPARE(buffer.read(output.data(), output.size()), qint64(2000));

        qint16 last = 0;
        std::memcpy(&last, output.constData() + output.size() - 2, 2);
        QCOMPARE(last, qint16(2000));
    }

    void testReset_forgetsTheStreamButNotTheRates()
    {
        PlayoutBuffer buffer;
        buffer.setSinkFormat(SinkRate, 1);
        ToneSource source(audiostream::PalSampleRate);
        buffer.write(source.nextMs(TargetMs + 10));
        readMs(buffer, 400);
        QCOMPARE(buffer.stats().underruns, quint64(1));
        buffer.write(source.nextMs(TargetMs + 10));
        readMs(buffer, 1);
        QVERIFY(buffer.isPlaying());

        buffer.reset();

        QVERIFY(!buffer.isPlaying());
        QCOMPARE(buffer.stats().reserveMs, 0);
        QCOMPARE(buffer.stats().underruns, quint64(0));
        const QByteArray silence = readMs(buffer, 10);
        QCOMPARE(silence, QByteArray(silence.size(), '\0'));

        // Still one channel: 10 bytes are five frames, not two and a half
        QByteArray room(10, '\0');
        QCOMPARE(buffer.read(room.data(), room.size()), qint64(10));
    }
};

QTEST_MAIN(TestAudioPlayoutBuffer)
#include "test_audioplayoutbuffer.moc"
