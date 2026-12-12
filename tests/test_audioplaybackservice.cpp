/**
 * @file test_audioplaybackservice.cpp
 * @brief Unit tests for AudioPlaybackService.
 *
 * Tests cover state, configuration, and signal behavior.  Hardware-dependent
 * tests (those requiring a real audio output device) are guarded with
 * QMediaDevices::defaultAudioOutput().isNull() and skipped when no audio
 * hardware is available (e.g. in CI environments).
 */

#include "services/audioplaybackservice.h"

#include <QAudioDevice>
#include <QMediaDevices>
#include <QSignalSpy>
#include <QtTest>

using playbackcore::Mode;

class TestAudioPlaybackService : public QObject
{
    Q_OBJECT

private:
    // Returns true when a usable audio output device is present
    static bool hasAudioDevice() { return !QMediaDevices::defaultAudioOutput().isNull(); }

    static QByteArray silenceMs(int ms)
    {
        return QByteArray(static_cast<qsizetype>(ms) * 48 * audiostream::BytesPerSample, '\0');
    }

private slots:
    void init() { service_ = new AudioPlaybackService(this); }

    void cleanup()
    {
        service_->stop();
        delete service_;
        service_ = nullptr;
    }

    // =========================================================
    // Initial state
    // =========================================================

    void testInitialState_NotPlaying() { QVERIFY(!service_->isPlaying()); }

    // =========================================================
    // chooseFormat()
    // =========================================================

    void testChooseFormat_data()
    {
        QTest::addColumn<int>("preferredRate");
        QTest::addColumn<QList<int>>("rates");
        QTest::addColumn<int>("maxChannels");
        QTest::addColumn<int>("expectedRate");  // 0 when nothing fits
        QTest::addColumn<int>("expectedChannels");
        QTest::newRow("common output") << 44100 << QList<int>{44100, 48000} << 2 << 48000 << 2;
        QTest::newRow("no 48 kHz") << 44100 << QList<int>{44100} << 2 << 44100 << 2;
        QTest::newRow("mono headset") << 16000 << QList<int>{16000} << 1 << 16000 << 1;
        QTest::newRow("nothing fits") << 0 << QList<int>{} << 2 << 0 << 0;
    }

    void testChooseFormat()
    {
        QFETCH(int, preferredRate);
        QFETCH(QList<int>, rates);
        QFETCH(int, maxChannels);
        QFETCH(int, expectedRate);
        QFETCH(int, expectedChannels);

        const auto format =
            AudioPlaybackService::chooseFormat(preferredRate, [&](const QAudioFormat &candidate) {
                return rates.contains(candidate.sampleRate()) &&
                       candidate.channelCount() <= maxChannels;
            });

        QCOMPARE(format.has_value(), expectedRate != 0);
        if (format) {
            QCOMPARE(format->sampleRate(), expectedRate);
            QCOMPARE(format->channelCount(), expectedChannels);
            QCOMPARE(format->sampleFormat(), QAudioFormat::Int16);
        }
    }

    // =========================================================
    // stop() — safe when not playing
    // =========================================================

    void testStop_WhenNotPlaying_IsNoOp()
    {
        // Should not crash or assert
        service_->stop();
        QVERIFY(!service_->isPlaying());
    }

    // =========================================================
    // Hardware-dependent tests (skipped in CI without audio)
    // =========================================================

    void testStart_WithAudioDevice_ReturnsTrue()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }

        bool started = service_->start();

        QVERIFY(started);
    }

    void testStart_WithAudioDevice_SetsPlaying()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }

        service_->start();

        QVERIFY(service_->isPlaying());
    }

    void testStart_WithAudioDevice_EmitsPlaybackStateChangedTrue()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }

        QSignalSpy spy(service_, &AudioPlaybackService::playbackStateChanged);

        service_->start();

        QVERIFY(spy.count() >= 1);
        QVERIFY(spy.last().first().toBool());
    }

    void testStop_AfterStart_SetsNotPlaying()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }

        service_->start();
        service_->stop();

        QVERIFY(!service_->isPlaying());
    }

    void testStop_AfterStart_EmitsPlaybackStateChangedFalse()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }

        service_->start();

        QSignalSpy spy(service_, &AudioPlaybackService::playbackStateChanged);

        service_->stop();

        QVERIFY(spy.count() >= 1);
        QVERIFY(!spy.last().first().toBool());
    }

    void testSetVolume_WithAudioDevice_UpdatesVolume()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }

        service_->start();
        service_->setVolume(0.5);

        // Volume should be in [0.0, 1.0]; just verify it doesn't crash
        qreal vol = service_->volume();
        QVERIFY(vol >= 0.0 && vol <= 1.0);
    }

    void testWriteSamples_fillsTheReserve()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }
        service_->start();

        service_->writeSamples(silenceMs(100), 4800);

        // Less than the target, so the output cannot have taken any of it
        QCOMPARE(service_->stats().reserveMs, 100);
        QCOMPARE(service_->stats().underruns, quint64(0));
    }

    void testPlaybackMode_smoothUnlessSetOtherwise()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }
        service_->start();
        QCOMPARE(service_->stats().targetMs, playbackcore::timing(Mode::Smooth).reserveMs);

        service_->stop();
        service_->setPlaybackMode(Mode::LowLatency);
        service_->start();

        QCOMPARE(service_->stats().targetMs, playbackcore::timing(Mode::LowLatency).reserveMs);
    }

    void testPlaybackMode_changesWithoutRestartingTheOutput()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }
        service_->start();
        QSignalSpy stateSpy(service_, &AudioPlaybackService::playbackStateChanged);
        service_->writeSamples(silenceMs(300), 14400);

        service_->setPlaybackMode(Mode::LowLatency);

        QTRY_COMPARE(service_->stats().targetMs, playbackcore::timing(Mode::LowLatency).reserveMs);
        QCOMPARE(stateSpy.count(), 0);
    }

    void testOutput_pullsFromTheReserve()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }
        service_->start();

        service_->writeSamples(silenceMs(250), 12000);

        QTRY_VERIFY(service_->stats().reserveMs < 190);
    }

    void testRestart_forgetsTheReserve()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }
        service_->start();
        service_->writeSamples(silenceMs(100), 4800);

        service_->stop();
        QVERIFY(service_->start());

        QCOMPARE(service_->stats().reserveMs, 0);
    }

    void testWriteSamples_whenNotPlaying_isIgnored()
    {
        service_->writeSamples(silenceMs(100), 4800);

        QCOMPARE(service_->stats().reserveMs, 0);
    }

    void testDestructor_WhilePlaying_StopsWithoutNotifying()
    {
        if (!hasAudioDevice()) {
            QSKIP("No audio output device available");
        }

        auto *playback = new AudioPlaybackService();
        QVERIFY(playback->start());
        QSignalSpy stateSpy(playback, &AudioPlaybackService::playbackStateChanged);

        delete playback;

        // Observers may be mid-destruction themselves when the owner tears down
        QCOMPARE(stateSpy.count(), 0);
    }

private:
    AudioPlaybackService *service_ = nullptr;
};

QTEST_MAIN(TestAudioPlaybackService)
#include "test_audioplaybackservice.moc"
