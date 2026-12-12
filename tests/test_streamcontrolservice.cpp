/**
 * @file test_streamcontrolservice.cpp
 * @brief Unit tests for StreamControlService: video and audio as one session over REST.
 *
 * The device's answers are given by hand through MockRestClient, so each test
 * decides exactly when a start or stop is answered.
 */

#include "mocks/mockrestclient.h"
#include "services/streamcontrolservice.h"

#include <QSignalSpy>
#include <QtTest>

#include <memory>

class TestStreamControlService : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<MockRestClient> rest_;
    std::unique_ptr<StreamControlService> control_;
    std::unique_ptr<QSignalSpy> started_;
    std::unique_ptr<QSignalSpy> startFailed_;
    std::unique_ptr<QSignalSpy> idle_;

    const QStringList startVideo_{QStringLiteral("start video 10.0.0.5:21000")};
    const QStringList startAudio_{QStringLiteral("start audio 10.0.0.5:21001")};
    const QStringList stopBoth_{QStringLiteral("stop video"), QStringLiteral("stop audio")};

    void start(const QString &host = QStringLiteral("10.0.0.5"))
    {
        control_->startAllStreams(host, 21000, 21001);
    }

    void answerStops()
    {
        rest_->mockEmitStreamStopped(DeviceStream::Video);
        rest_->mockEmitStreamStopped(DeviceStream::Audio);
    }

private slots:
    void init()
    {
        rest_ = std::make_unique<MockRestClient>();
        control_ = std::make_unique<StreamControlService>(rest_.get());
        started_ = std::make_unique<QSignalSpy>(control_.get(), &IStreamControlService::started);
        startFailed_ =
            std::make_unique<QSignalSpy>(control_.get(), &IStreamControlService::startFailed);
        idle_ = std::make_unique<QSignalSpy>(control_.get(), &IStreamControlService::idle);
    }

    void cleanup()
    {
        idle_.reset();
        startFailed_.reset();
        started_.reset();
        control_.reset();
        rest_.reset();
    }

    void testInitially_isIdle() { QVERIFY(control_->isIdle()); }

    void testStart_asksForAudioOnceVideoIsAccepted()
    {
        start();
        QCOMPARE(rest_->mockTakeStreamRequests(), startVideo_);
        QVERIFY(!control_->isIdle());

        rest_->mockEmitStreamStarted(DeviceStream::Video);
        QCOMPARE(rest_->mockTakeStreamRequests(), startAudio_);
        QCOMPARE(started_->count(), 0);

        rest_->mockEmitStreamStarted(DeviceStream::Audio);
        QCOMPARE(started_->count(), 1);
        QCOMPARE(startFailed_->count(), 0);
        QCOMPARE(idle_->count(), 1);
        QVERIFY(control_->isIdle());
    }

    void testStart_videoRefused_failsOnceWithoutAskingForAudio()
    {
        start();
        rest_->mockTakeStreamRequests();

        rest_->mockEmitStreamStartFailed(DeviceStream::Video, QStringLiteral("no link"));

        QCOMPARE(rest_->mockTakeStreamRequests(), QStringList());
        QCOMPARE(startFailed_->count(), 1);
        QCOMPARE(startFailed_->first().first().toString(), QStringLiteral("no link"));
        QVERIFY(control_->isIdle());
        QCOMPARE(idle_->count(), 1);
    }

    void testStart_audioRefused_failsOnceAndStaysStoppable()
    {
        start();
        rest_->mockEmitStreamStarted(DeviceStream::Video);
        rest_->mockEmitStreamStartFailed(DeviceStream::Audio, QStringLiteral("no link"));
        QCOMPARE(startFailed_->count(), 1);
        QCOMPARE(started_->count(), 0);
        rest_->mockTakeStreamRequests();

        control_->stopAllStreams();

        QCOMPARE(rest_->mockTakeStreamRequests(), stopBoth_);
    }

    void testStartFailed_receiverStopsAtOnce_idleWaitsForTheStops()
    {
        connect(control_.get(), &IStreamControlService::startFailed, control_.get(),
                &IStreamControlService::stopAllStreams);
        start();
        rest_->mockEmitStreamStartFailed(DeviceStream::Video, QStringLiteral("no link"));
        QCOMPARE(idle_->count(), 0);
        QVERIFY(!control_->isIdle());

        answerStops();

        QCOMPARE(idle_->count(), 1);
    }

    void testStop_isIdleOnceBothStopsAreAnswered()
    {
        control_->stopAllStreams();
        QCOMPARE(rest_->mockTakeStreamRequests(), stopBoth_);
        QVERIFY(!control_->isIdle());

        rest_->mockEmitStreamStopped(DeviceStream::Video);
        QVERIFY(!control_->isIdle());
        QCOMPARE(idle_->count(), 0);

        rest_->mockEmitStreamStopped(DeviceStream::Audio);
        QVERIFY(control_->isIdle());
        QCOMPARE(idle_->count(), 1);
    }

    void testStop_failure_settlesAndIsOnlyLogged()
    {
        control_->stopAllStreams();
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("gone away")));
        rest_->mockEmitStreamStopFailed(DeviceStream::Video, QStringLiteral("gone away"));
        rest_->mockEmitStreamStopped(DeviceStream::Audio);

        QVERIFY(control_->isIdle());
        QCOMPARE(idle_->count(), 1);
        QCOMPARE(startFailed_->count(), 0);
    }

    void testStopDuringStart_waitsForTheAnswerThenStops_data()
    {
        QTest::addColumn<bool>("videoAnswered");
        QTest::addColumn<bool>("accepted");
        QTest::newRow("video accepted") << false << true;
        QTest::newRow("video refused") << false << false;
        QTest::newRow("audio accepted") << true << true;
        QTest::newRow("audio refused") << true << false;
    }

    void testStopDuringStart_waitsForTheAnswerThenStops()
    {
        QFETCH(bool, videoAnswered);
        QFETCH(bool, accepted);
        start();
        if (videoAnswered) {
            rest_->mockEmitStreamStarted(DeviceStream::Video);
        }
        rest_->mockTakeStreamRequests();

        control_->stopAllStreams();
        QCOMPARE(rest_->mockTakeStreamRequests(), QStringList());
        QVERIFY(!control_->isIdle());

        const DeviceStream pending = videoAnswered ? DeviceStream::Audio : DeviceStream::Video;
        if (accepted) {
            rest_->mockEmitStreamStarted(pending);
        } else {
            rest_->mockEmitStreamStartFailed(pending, QStringLiteral("too late"));
        }
        QCOMPARE(rest_->mockTakeStreamRequests(), stopBoth_);
        QCOMPARE(started_->count(), 0);
        QCOMPARE(startFailed_->count(), 0);

        answerStops();
        QVERIFY(control_->isIdle());
        QCOMPARE(idle_->count(), 1);
    }

    void testRestartWhileStopping_startsOnlyAfterTheStopsAreAnswered()
    {
        control_->stopAllStreams();
        rest_->mockTakeStreamRequests();

        start();
        QCOMPARE(rest_->mockTakeStreamRequests(), QStringList());
        answerStops();

        QCOMPARE(rest_->mockTakeStreamRequests(), startVideo_);
        QCOMPARE(idle_->count(), 0);
    }

    void testRestartDuringStart_lateFailureDoesNotReachTheNewSession()
    {
        start(QStringLiteral("10.0.0.9"));
        control_->stopAllStreams();
        start();
        rest_->mockTakeStreamRequests();

        rest_->mockEmitStreamStartFailed(DeviceStream::Video, QStringLiteral("old failure"));
        QCOMPARE(startFailed_->count(), 0);
        QCOMPARE(rest_->mockTakeStreamRequests(), stopBoth_);
        answerStops();
        QCOMPARE(rest_->mockTakeStreamRequests(), startVideo_);

        rest_->mockEmitStreamStarted(DeviceStream::Video);
        rest_->mockEmitStreamStarted(DeviceStream::Audio);
        QCOMPARE(started_->count(), 1);
    }

    void testStopAfterQueuedRestart_dropsTheRestart()
    {
        control_->stopAllStreams();
        start();
        control_->stopAllStreams();
        rest_->mockTakeStreamRequests();

        answerStops();

        QCOMPARE(rest_->mockTakeStreamRequests(), QStringList());
        QVERIFY(control_->isIdle());
    }

    void testStartWhileStarting_replacesTheEarlierSession()
    {
        start(QStringLiteral("10.0.0.9"));
        start();
        rest_->mockTakeStreamRequests();

        rest_->mockEmitStreamStarted(DeviceStream::Video);
        QCOMPARE(rest_->mockTakeStreamRequests(), stopBoth_);
        answerStops();

        QCOMPARE(rest_->mockTakeStreamRequests(), startVideo_);
    }

    void testDestroyedWhileWaiting_lateAnswerIsHarmless()
    {
        start();
        idle_.reset();
        startFailed_.reset();
        started_.reset();
        control_.reset();

        rest_->mockEmitStreamStarted(DeviceStream::Video);

        QCOMPARE(rest_->mockTakeStreamRequests(), startVideo_);
    }
};

QTEST_MAIN(TestStreamControlService)
#include "test_streamcontrolservice.moc"
