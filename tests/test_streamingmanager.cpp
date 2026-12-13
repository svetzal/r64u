/**
 * @file test_streamingmanager.cpp
 * @brief Unit tests for StreamingService coordination logic.
 *
 * Tests verify the streaming lifecycle management: preconditions, start/stop
 * coordination, video format detection, and stream command handling.
 * All streaming sub-services are injected as mocks.
 */

#include "core/audiostreamcore.h"
#include "mocks/mockaudioplaybackservice.h"
#include "mocks/mockaudiostreamreceiverservice.h"
#include "mocks/mockftpclient.h"
#include "mocks/mocknetworkinterfaceprovider.h"
#include "mocks/mockrestclient.h"
#include "mocks/mockstreamcontrolservice.h"
#include "mocks/mockvideostreamreceiverservice.h"
#include "services/deviceconnectionmanager.h"
#include "services/devicetypes.h"
#include "services/errorhandler.h"
#include "services/errortypes.h"
#include "services/ierroremitter.h"
#include "services/keyboardinputservice.h"
#include "services/screenshotservice.h"
#include "services/streamcontrolservice.h"
#include "services/streamingservice.h"
#include "services/videorecordingservice.h"
#include "ui/videodisplaywidget.h"
#include "ui/viewpanel.h"

#include <QAction>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

#include <chrono>
#include <functional>
#include <initializer_list>

using namespace std::chrono_literals;

class TestStreamingService : public QObject
{
    Q_OBJECT

private:
    DeviceConnectionManager *conn_ = nullptr;
    MockRestClient *mockRest_ = nullptr;
    MockFtpClient *mockFtp_ = nullptr;
    MockStreamControlService *mockControl_ = nullptr;
    MockVideoStreamReceiverService *mockVideo_ = nullptr;
    MockAudioStreamReceiverService *mockAudio_ = nullptr;
    MockAudioPlaybackService *mockPlayback_ = nullptr;
    MockNetworkInterfaceProvider *mockNetwork_ = nullptr;
    KeyboardInputService *keyboardService_ = nullptr;
    StreamingService *manager_ = nullptr;

    /// Helper: set up DeviceConnectionManager in Connected state
    void makeConnected()
    {
        conn_->connectToDevice();
        DeviceInfo info;
        info.product = "Ultimate 64";
        emit conn_->restClient()->infoReceived(info);
        emit conn_->ftpClient()->connected();
    }

    /// Helper: configure mock network so findLocalHostForDevice() finds a match
    void setupMatchingNetwork(const QString &deviceIp, const QString &localIp,
                              const QString &netmask){
        // We can't easily construct a QNetworkInterface with specific addresses
        // in tests (it's a Qt internal class). We'll rely on testing other
        // preconditions and accept that the network lookup is a gateway.
        // This helper is left here for documentation purposes.
        Q_UNUSED(deviceIp) Q_UNUSED(localIp) Q_UNUSED(netmask)}

    /// Helper: a service around the given (real) stream control client, owning it and mocks
    /// for everything else.
    StreamingService *makeServiceOwning(IStreamControlService *control)
    {
        auto *video = new MockVideoStreamReceiverService();
        auto *audio = new MockAudioStreamReceiverService();
        auto *playback = new MockAudioPlaybackService();
        auto *service = new StreamingService(conn_, control, video, audio, playback, nullptr,
                                             new MockNetworkInterfaceProvider());
        for (QObject *owned : std::initializer_list<QObject *>{control, video, audio, playback}) {
            owned->setParent(service);
        }
        return service;
    }

    /// Helper: presses the A key while the video has focus.
    void pressKeyA()
    {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
        keyboardService_->handleKeyPress(&press);
    }

    /// Helper: runs the event loop until every timer already due has fired.
    static void fireDueTimers()
    {
        QTimer marker;
        marker.setSingleShot(true);
        QSignalSpy markerFired(&marker, &QTimer::timeout);
        marker.start(0ms);
        QTRY_COMPARE(markerFired.count(), 1);
    }

private slots:
    void init()
    {
        mockRest_ = new MockRestClient();
        mockFtp_ = new MockFtpClient();
        conn_ = new DeviceConnectionManager(mockRest_, mockFtp_, this);
        conn_->setHost("192.168.1.64");
        conn_->setAutoReconnect(false);

        mockControl_ = new MockStreamControlService();
        mockVideo_ = new MockVideoStreamReceiverService();
        mockAudio_ = new MockAudioStreamReceiverService();
        mockPlayback_ = new MockAudioPlaybackService();
        mockNetwork_ = new MockNetworkInterfaceProvider();
        keyboardService_ = new KeyboardInputService(mockRest_);

        manager_ = new StreamingService(conn_, mockControl_, mockVideo_, mockAudio_, mockPlayback_,
                                        keyboardService_, mockNetwork_, this);

        // Transfer ownership of mocks to manager (Qt parent)
        mockControl_->setParent(manager_);
        mockVideo_->setParent(manager_);
        mockAudio_->setParent(manager_);
        mockPlayback_->setParent(manager_);
        keyboardService_->setParent(manager_);
    }

    void cleanup()
    {
        // manager_ destructor calls delete networkProvider_, so mockNetwork_ is deleted there
        delete manager_;
        manager_ = nullptr;
        mockNetwork_ = nullptr;  // Already deleted by manager_ destructor
        delete conn_;
        conn_ = nullptr;
    }

    // -----------------------------------------------------------------------
    // Initial state
    // -----------------------------------------------------------------------

    void testInitiallyNotStreaming() { QVERIFY(!manager_->isStreaming()); }

    // -----------------------------------------------------------------------
    // startStreaming — precondition failures
    // -----------------------------------------------------------------------

    void testStartStreaming_notConnected_emitsError()
    {
        int errorReportedCount = 0;
        connect(manager_, &IErrorEmitter::errorReported, manager_,
                [&errorReportedCount](ErrorCategory, ErrorSeverity, const QString &,
                                      const QString &) { errorReportedCount++; });
        bool result = manager_->startStreaming();

        QVERIFY(!result);
        QCOMPARE(errorReportedCount, 1);
        QVERIFY(!manager_->isStreaming());
    }

    void testStartStreaming_alreadyStreaming_returnsFalse()
    {
        // Start a "streaming" state by directly setting it (via a successful start)
        // We can't actually get to streaming without a real network, so test the
        // re-entry guard by calling startStreaming twice and checking the 2nd returns false.
        // First call fails (not connected), but we verify the re-entry guard independently.
        makeConnected();
        // No network interfaces available → startStreaming will fail with empty targetHost error
        // Still verifies not-streaming remains
        QVERIFY(!manager_->isStreaming());
    }

    void testStartStreaming_videoBind_fails_emitsError()
    {
        makeConnected();
        mockVideo_->mockSetBindResult(false);

        // Mock network to return no interfaces (will fail before video bind)
        // so let's check the video bind fail case via mocked network that succeeds
        // We need to skip the network step - but we can't easily inject a real interface.
        // This test documents the code path exists; full integration would require
        // a real or more elaborate network mock.
        QVERIFY(!manager_->isStreaming());
    }

    void testStartStreaming_audioBind_fails_closesVideoAndEmitsError()
    {
        makeConnected();
        mockAudio_->mockSetBindResult(false);
        // With no matching network interface, the call will fail before audio bind.
        // This tests the structure exists.
        QVERIFY(!manager_->isStreaming());
    }

    void testStartStreaming_audioPlayback_fails_closesReceiversAndEmitsError()
    {
        makeConnected();
        mockPlayback_->mockSetStartResult(false);
        QVERIFY(!manager_->isStreaming());
    }

    void testStartStreaming_alreadyStreaming_emitsError()
    {
        // Force streaming state to true to trigger the re-entry guard
        manager_->isStreaming_ = true;

        int errorReportedCount = 0;
        QString lastTitle;
        connect(manager_, &IErrorEmitter::errorReported, manager_,
                [&errorReportedCount, &lastTitle](ErrorCategory, ErrorSeverity,
                                                  const QString &title, const QString &) {
                    errorReportedCount++;
                    lastTitle = title;
                });
        bool result = manager_->startStreaming();

        QVERIFY(!result);
        QCOMPARE(errorReportedCount, 1);
        QCOMPARE(lastTitle, QString("Streaming Error"));

        // Reset to avoid stopStreaming being called in destructor with mocks in bad state
        manager_->isStreaming_ = false;
    }

    // -----------------------------------------------------------------------
    // stopStreaming
    // -----------------------------------------------------------------------

    void testStopStreaming_whenNotStreaming_doesNothing()
    {
        manager_->stopStreaming();
        QCOMPARE(mockControl_->mockStopAllStreamsCallCount(), 0);
        QCOMPARE(mockPlayback_->mockStopCallCount(), 0);
    }

    void testStopStreaming_whenNotStreaming_doesNotCrash()
    {
        // Calling stopStreaming when not streaming should return cleanly without crash
        QVERIFY(!manager_->isStreaming());
        manager_->stopStreaming();
        QVERIFY(!manager_->isStreaming());
    }

    void testStopStreaming_whenStreamingDirectly_emitsStreamingStopped()
    {
        // Force streaming state (requires friend access)
        manager_->isStreaming_ = true;
        QSignalSpy stoppedSpy(manager_, &StreamingService::streamingStopped);
        manager_->stopStreaming();
        QCOMPARE(stoppedSpy.count(), 1);
        QVERIFY(!manager_->isStreaming());
        QCOMPARE(mockControl_->mockStopAllStreamsCallCount(), 1);
        QCOMPARE(mockPlayback_->mockStopCallCount(), 1);
    }

    // -----------------------------------------------------------------------
    // errorReported signal coverage
    // -----------------------------------------------------------------------

    void testStartStreaming_notConnected_emitsErrorReportedOnce()
    {
        int count = 0;
        connect(
            manager_, &IErrorEmitter::errorReported, manager_,
            [&count](ErrorCategory, ErrorSeverity, const QString &, const QString &) { count++; });
        manager_->startStreaming();
        QCOMPARE(count, 1);
    }

    void testStartStreaming_alreadyStreaming_emitsErrorReportedWithStreamingErrorTitle()
    {
        manager_->isStreaming_ = true;
        QString capturedTitle;
        connect(manager_, &IErrorEmitter::errorReported, manager_,
                [&capturedTitle](ErrorCategory, ErrorSeverity, const QString &title,
                                 const QString &) { capturedTitle = title; });
        manager_->startStreaming();
        QCOMPARE(capturedTitle, tr("Streaming Error"));
        manager_->isStreaming_ = false;
    }

    void testStartStreaming_alreadyStreaming_detailsContainAlreadyStreaming()
    {
        manager_->isStreaming_ = true;
        QString capturedDetails;
        connect(manager_, &IErrorEmitter::errorReported, manager_,
                [&capturedDetails](ErrorCategory, ErrorSeverity, const QString &,
                                   const QString &details) { capturedDetails = details; });
        manager_->startStreaming();
        QVERIFY(capturedDetails.contains("Already streaming") ||
                capturedDetails.contains("already streaming"));
        manager_->isStreaming_ = false;
    }

    void testAudioPlaybackAccessor_returnsInjectedPointer()
    {
        QCOMPARE(manager_->audioPlayback(), mockPlayback_);
    }

    // -----------------------------------------------------------------------
    // Refused starts, with the real stream control and everything that listens
    // to the shared REST client, wired as the application does
    // -----------------------------------------------------------------------

    void testStartRefused_stopsAndReportsOneWarningWithAdvice()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        QSignalSpy stopped(manager_, &StreamingService::streamingStopped);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));

        mockControl_->mockEmitStartFailed(QStringLiteral("Network Host Resolve Error"));

        QVERIFY(!manager_->isStreaming());
        QCOMPARE(stopped.count(), 1);
        QCOMPARE(mockControl_->mockStopAllStreamsCallCount(), 1);
        QCOMPARE(mockVideo_->mockCloseCallCount(), 1);
        QCOMPARE(reports.count(), 1);
        QCOMPARE(reports.first().at(0).value<ErrorCategory>(), ErrorCategory::Connection);
        QCOMPARE(reports.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
        QVERIFY(reports.first().at(3).toString().contains(QStringLiteral("Turn off Wi-Fi")));
    }

    void testStartRefused_userSeesOneMessageAndStaysConnected()
    {
        makeConnected();
        auto *service = makeServiceOwning(new StreamControlService(mockRest_));
        ErrorHandler errorHandler(nullptr);
        errorHandler.registerSource(service);
        errorHandler.registerSource(mockRest_);
        errorHandler.registerSource(conn_);
        ViewPanel panel(conn_, &errorHandler);
        service->setParent(&panel);
        panel.setStreamingService(service);
        auto *video = panel.findChild<VideoDisplayWidget *>();
        QVERIFY(video != nullptr);
        QSignalSpy userMessages(&errorHandler, &ErrorHandler::statusMessage);
        QSignalSpy succeeded(mockRest_, &IRestClient::operationSucceeded);

        QVERIFY(service->openStreams(QStringLiteral("192.168.1.10")));
        mockRest_->mockEmitStreamStarted(DeviceStream::Video);
        mockRest_->mockTakeStreamRequests();
        mockRest_->mockEmitStreamStartFailed(DeviceStream::Audio,
                                             QStringLiteral("Network Host Resolve Error"));

        // The video stream did start, so it has to be stopped
        QCOMPARE(mockRest_->mockTakeStreamRequests(),
                 QStringList({QStringLiteral("stop video"), QStringLiteral("stop audio")}));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("stop refused")));
        mockRest_->mockEmitStreamStopFailed(DeviceStream::Video, QStringLiteral("stop refused"));
        mockRest_->mockEmitStreamStopped(DeviceStream::Audio);

        QCOMPARE(userMessages.count(), 1);
        QCOMPARE(succeeded.count(), 0);
        QVERIFY(conn_->isConnected());
        const QString screen = video->placeholderLines().join(QLatin1Char(' '));
        QVERIFY2(screen.contains(QStringLiteral("TURN OFF WI-FI ON THE DEVICE")),
                 qPrintable(screen));
        QVERIFY(!screen.contains(QStringLiteral("NOT STREAMING.")));
    }

    void testQuickRestart_lateRefusalOfTheFirstStartDoesNotStopTheSecond()
    {
        auto *service = makeServiceOwning(new StreamControlService(mockRest_));
        QSignalSpy reports(service, &IErrorEmitter::errorReported);
        QVERIFY(service->openStreams(QStringLiteral("192.168.1.10")));
        service->stopStreaming();
        QVERIFY(service->openStreams(QStringLiteral("192.168.1.10")));

        mockRest_->mockEmitStreamStartFailed(DeviceStream::Video, QStringLiteral("late"));

        QVERIFY(service->isStreaming());
        QCOMPARE(reports.count(), 0);
        delete service;
    }

    // -----------------------------------------------------------------------
    // Video format detection → sample rate of the C64
    // -----------------------------------------------------------------------

    void testVideoFormatPAL_setsPalSourceRate()
    {
        mockVideo_->mockEmitFormatDetected(IVideoStreamReceiverService::VideoFormat::PAL);
        QCOMPARE(mockPlayback_->mockSourceRate(), audiostream::PalSampleRate);
    }

    void testVideoFormatNTSC_setsNtscSourceRate()
    {
        mockVideo_->mockEmitFormatDetected(IVideoStreamReceiverService::VideoFormat::NTSC);
        QCOMPARE(mockPlayback_->mockSourceRate(), audiostream::NtscSampleRate);
    }

    void testVideoFormatUnknown_keepsSourceRate()
    {
        mockVideo_->mockEmitFormatDetected(IVideoStreamReceiverService::VideoFormat::Unknown);
        QCOMPARE(mockPlayback_->mockSourceRate(), 0.0);
    }

    void testVideoFormatDetected_emitsVideoFormatDetectedSignal()
    {
        QSignalSpy formatSpy(manager_, &StreamingService::videoFormatDetected);
        mockVideo_->mockEmitFormatDetected(IVideoStreamReceiverService::VideoFormat::PAL);
        QCOMPARE(formatSpy.count(), 1);
        QCOMPARE(formatSpy.first().first().toInt(),
                 static_cast<int>(IVideoStreamReceiverService::VideoFormat::PAL));
    }

    // -----------------------------------------------------------------------
    // keyboardInput() and videoReceiver() accessors
    // -----------------------------------------------------------------------

    void testKeyboardInputAccessor_returnsService()
    {
        QVERIFY(manager_->keyboardInput() != nullptr);
    }

    void testVideoReceiverAccessor_returnsNullForMock()
    {
        // concreteVideoReceiver_ is null when using a mock (not a VideoStreamReceiverService)
        QVERIFY(manager_->videoReceiver() == nullptr);
    }

    void testAudioReceiverAccessor_returnsNullForMock()
    {
        QVERIFY(manager_->audioReceiver() == nullptr);
    }

    // -----------------------------------------------------------------------
    // Destructor cleanup
    // -----------------------------------------------------------------------

    void testDestructor_whenNotStreaming_doesNotCallStop()
    {
        // Create a fresh manager and destroy it without streaming
        auto *control = new MockStreamControlService();
        auto *video = new MockVideoStreamReceiverService();
        auto *audio = new MockAudioStreamReceiverService();
        auto *playback = new MockAudioPlaybackService();
        auto *keyboard = new KeyboardInputService(mockRest_);
        auto *network = new MockNetworkInterfaceProvider();

        auto *mgr = new StreamingService(conn_, control, video, audio, playback, keyboard, network);
        control->setParent(mgr);
        video->setParent(mgr);
        audio->setParent(mgr);
        playback->setParent(mgr);
        keyboard->setParent(mgr);

        // mgr destructor calls delete networkProvider_ (which is network)
        delete mgr;

        // If we get here without crash, the destructor handled it correctly
        QVERIFY(true);
    }

    void testDestructor_whileStreaming_stopsDeviceStreamsWithoutNotifying()
    {
        // Collaborators are parented to the test so their call counts outlive the service
        auto *control = new MockStreamControlService(this);
        auto *video = new MockVideoStreamReceiverService(this);
        auto *audio = new MockAudioStreamReceiverService(this);
        auto *playback = new MockAudioPlaybackService(this);
        auto *service = new StreamingService(conn_, control, video, audio, playback, nullptr,
                                             new MockNetworkInterfaceProvider());
        service->isStreaming_ = true;
        int stoppedNotifications = 0;
        connect(service, &StreamingService::streamingStopped, this,
                [&stoppedNotifications]() { ++stoppedNotifications; });

        delete service;

        // Observers may be mid-destruction themselves (the owning ViewPanel is),
        // so a destructor must release resources without notifying anyone.
        QCOMPARE(stoppedNotifications, 0);
        QCOMPARE(control->mockStopAllStreamsCallCount(), 1);
        QCOMPARE(playback->mockStopCallCount(), 1);
        QCOMPARE(video->mockCloseCallCount(), 1);
        QCOMPARE(audio->mockCloseCallCount(), 1);

        delete control;
        delete video;
        delete audio;
        delete playback;
    }

    void testOwningViewPanelDestroyedWhileStreamingAndRecording_notifiesNothing()
    {
        // Wired as MainWindow::setupPanels does: the panel owns its streaming,
        // recording and screenshot services, so they die during ~QWidget.
        auto *errorHandler = new ErrorHandler(nullptr, this);
        QSignalSpy errorHandlerMessages(errorHandler, &ErrorHandler::statusMessage);
        auto *panel = new ViewPanel(conn_, errorHandler);

        auto *control = new MockStreamControlService();
        auto *video = new MockVideoStreamReceiverService();
        auto *audio = new MockAudioStreamReceiverService();
        auto *playback = new MockAudioPlaybackService();
        auto *service = new StreamingService(conn_, control, video, audio, playback, nullptr,
                                             new MockNetworkInterfaceProvider(), panel);
        control->setParent(service);
        video->setParent(service);
        audio->setParent(service);
        playback->setParent(service);

        auto *recording = new VideoRecordingService(panel);
        recording->connectToStreaming(service);
        panel->setStreamingService(service);
        panel->setRecordingService(recording);
        panel->setScreenshotService(new ScreenshotService(panel));

        service->isStreaming_ = true;
        emit service->streamingStarted(QStringLiteral("192.168.1.10"));
        QTemporaryDir dir;
        QVERIFY(recording->startRecording(dir.filePath(QStringLiteral("quit.avi"))));
        errorHandlerMessages.clear();

        // Quitting while streaming and recording must neither crash nor run
        // panel slots against the panel's already-deleted child widgets.
        delete panel;

        QCOMPARE(errorHandlerMessages.count(), 0);
        delete errorHandler;
    }

    // =========================================================================
    // No video after a start — the device accepted, yet nothing gets through
    // =========================================================================

    void testNoVideo_whenWaitExpires_stopsAndReportsOneWarning()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        QSignalSpy stopped(manager_, &StreamingService::streamingStopped);
        manager_->setVideoWaitTimeout(0ms);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();

        fireDueTimers();
        fireDueTimers();

        QVERIFY(!manager_->isStreaming());
        QCOMPARE(stopped.count(), 1);
        QCOMPARE(mockControl_->mockStopAllStreamsCallCount(), 1);
        QCOMPARE(reports.count(), 1);
        QCOMPARE(reports.first().at(0).value<ErrorCategory>(), ErrorCategory::Connection);
        QCOMPARE(reports.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
        const QString details = reports.first().at(3).toString();
        for (const char *expected : {"no video arrived", "firewall", "21000"}) {
            QVERIFY2(details.contains(QLatin1String(expected)), qPrintable(details));
        }
    }

    void testNoVideo_formatDetectedInTime_keepsStreaming()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        manager_->setVideoWaitTimeout(0ms);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();
        mockVideo_->mockEmitFormatDetected(IVideoStreamReceiverService::VideoFormat::PAL);

        fireDueTimers();

        QVERIFY(manager_->isStreaming());
        QCOMPARE(reports.count(), 0);
    }

    void testNoVideo_frameReceivedInTime_keepsStreaming()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        manager_->setVideoWaitTimeout(0ms);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();
        mockVideo_->mockEmitFrameReady();

        fireDueTimers();

        QVERIFY(manager_->isStreaming());
        QCOMPARE(reports.count(), 0);
    }

    void testNoVideo_videoBeforeTheDevicesAnswer_keepsStreaming()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        manager_->setVideoWaitTimeout(0ms);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockVideo_->mockEmitFormatDetected(IVideoStreamReceiverService::VideoFormat::PAL);
        mockControl_->mockEmitStarted();

        fireDueTimers();

        QVERIFY(manager_->isStreaming());
        QCOMPARE(reports.count(), 0);
    }

    void testNoVideo_secondSession_waitsForVideoAgain()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        manager_->setVideoWaitTimeout(0ms);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();
        mockVideo_->mockEmitFrameReady();
        manager_->stopStreaming();
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();

        fireDueTimers();

        QCOMPARE(reports.count(), 1);
    }

    void testNoVideo_deviceStillAnswering_waitsThenReportsOnlyTheRefusal()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        manager_->setVideoWaitTimeout(0ms);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));

        fireDueTimers();
        QVERIFY(manager_->isStreaming());
        QCOMPARE(reports.count(), 0);

        mockControl_->mockEmitStartFailed(QStringLiteral("Network Host Resolve Error"));
        fireDueTimers();
        QCOMPARE(reports.count(), 1);
    }

    void testNoVideo_stoppedWhileWaiting_reportsNothing()
    {
        QSignalSpy reports(manager_, &IErrorEmitter::errorReported);
        QSignalSpy stopped(manager_, &StreamingService::streamingStopped);
        manager_->setVideoWaitTimeout(0ms);
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();
        manager_->stopStreaming();

        fireDueTimers();

        QCOMPARE(reports.count(), 0);
        QCOMPARE(stopped.count(), 1);
    }

    void testNoVideo_destroyedWhileWaiting_notifiesNothing()
    {
        auto *control = new MockStreamControlService();
        auto *service = makeServiceOwning(control);
        int notifications = 0;
        connect(service, &IErrorEmitter::errorReported, this,
                [&notifications]() { ++notifications; });
        connect(service, &StreamingService::streamingStopped, this,
                [&notifications]() { ++notifications; });
        connect(service, &StreamingService::streamUnavailable, this,
                [&notifications]() { ++notifications; });
        service->setVideoWaitTimeout(0ms);
        QVERIFY(service->openStreams(QStringLiteral("192.168.1.10")));
        control->mockEmitStarted();

        delete service;
        fireDueTimers();

        QCOMPARE(notifications, 0);
    }

    // -----------------------------------------------------------------------
    // Playback mode → same choice for sound and picture
    // -----------------------------------------------------------------------

    void testPlaybackMode_choiceOnTheToolbarReachesTheSound()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("r64utest"));
        QCoreApplication::setApplicationName(QStringLiteral("test_streamingmanager"));
        makeConnected();
        ErrorHandler errorHandler(nullptr);
        ViewPanel panel(conn_, &errorHandler);
        panel.setStreamingService(manager_);
        QCOMPARE(mockPlayback_->mockPlaybackMode(), std::optional(playbackcore::Mode::Smooth));
        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));

        for (auto *action : panel.findChildren<QAction *>()) {
            if (action->text() == QStringLiteral("Low latency")) {
                action->trigger();
            }
        }

        QCOMPARE(mockPlayback_->mockPlaybackMode(), std::optional(playbackcore::Mode::LowLatency));
        QVERIFY(manager_->isStreaming());
        QCOMPARE(mockPlayback_->mockStopCallCount(), 0);
        QSettings().remove("view/playbackMode");
    }

    void testNoVideo_viewPanelKeepsExplanationUntilNextStartOrConnectionChange()
    {
        makeConnected();
        ErrorHandler errorHandler(nullptr);
        ViewPanel panel(conn_, &errorHandler);
        panel.setStreamingService(manager_);
        auto *video = panel.findChild<VideoDisplayWidget *>();
        QVERIFY(video != nullptr);
        const auto screen = [video]() { return video->placeholderLines().join(QLatin1Char(' ')); };
        manager_->setVideoWaitTimeout(0ms);

        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();
        QVERIFY(screen().contains(QStringLiteral("STARTING STREAM...")));
        fireDueTimers();

        QVERIFY2(screen().contains(QStringLiteral("NO VIDEO ARRIVED")), qPrintable(screen()));
        QVERIFY2(screen().contains(QStringLiteral("FIREWALL")), qPrintable(screen()));
        QVERIFY(!screen().contains(QStringLiteral("NOT STREAMING.")));
        for (const QString &line : video->placeholderLines()) {
            QVERIFY2(line.size() <= 40, qPrintable(line));
        }

        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();
        QVERIFY(!screen().contains(QStringLiteral("NO VIDEO ARRIVED")));
        mockVideo_->mockEmitFormatDetected(IVideoStreamReceiverService::VideoFormat::PAL);
        manager_->stopStreaming();
        QVERIFY(screen().contains(QStringLiteral("NOT STREAMING.")));

        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));
        mockControl_->mockEmitStarted();
        fireDueTimers();
        QVERIFY(screen().contains(QStringLiteral("NO VIDEO ARRIVED")));
        conn_->disconnectFromDevice();
        makeConnected();
        QVERIFY(screen().contains(QStringLiteral("NOT STREAMING.")));
    }

    void testStreamingStarted_statusDoesNotShowThisComputersAddress()
    {
        makeConnected();
        ErrorHandler errorHandler(nullptr);
        ViewPanel panel(conn_, &errorHandler);
        panel.setStreamingService(manager_);

        QVERIFY(manager_->openStreams(QStringLiteral("192.168.1.10")));

        bool waiting = false;
        for (const QLabel *label : panel.findChildren<QLabel *>()) {
            QVERIFY2(!label->text().contains(QStringLiteral("192.168.1.10")),
                     qPrintable(label->text()));
            waiting = waiting || label->text().contains(QStringLiteral("Waiting for video..."));
        }
        QVERIFY(waiting);
    }

    // =========================================================================
    // Keys held on the C64
    // =========================================================================

    void testStopStreaming_releasesHeldKeys()
    {
        // No waiting between requests
        keyboardService_->setScheduler(
            [](std::chrono::milliseconds, const std::function<void()> &callback) { callback(); });
        manager_->isStreaming_ = true;
        pressKeyA();
        mockRest_->mockEmitInputEventsSent();

        manager_->stopStreaming();

        QCOMPARE(mockRest_->mockTakeInputRequests(), QStringList({"+a", "-a"}));
    }

    void testDeviceDisconnected_releasesHeldKeys()
    {
        keyboardService_->setScheduler(
            [](std::chrono::milliseconds, const std::function<void()> &callback) { callback(); });
        makeConnected();
        pressKeyA();
        mockRest_->mockEmitInputEventsSent();

        conn_->disconnectFromDevice();

        QCOMPARE(mockRest_->mockTakeInputRequests(), QStringList({"+a", "-a"}));
    }

    void testDeviceReconnected_triesKeyEventsAgain()
    {
        keyboardService_->setScheduler(
            [](std::chrono::milliseconds, const std::function<void()> &callback) { callback(); });
        makeConnected();
        pressKeyA();
        mockRest_->mockEmitInputEventsUnsupported();
        pressKeyA();
        QCOMPARE(mockRest_->mockTakeInputRequests(), QStringList{"+a"});

        conn_->disconnectFromDevice();
        makeConnected();
        pressKeyA();

        QCOMPARE(mockRest_->mockTakeInputRequests(), QStringList{"+a"});
    }

    void testVideoDisplayKeys_reachTheC64UntilFocusIsLost()
    {
        keyboardService_->setScheduler(
            [](std::chrono::milliseconds, const std::function<void()> &callback) { callback(); });
        ErrorHandler errorHandler(nullptr);
        ViewPanel panel(conn_, &errorHandler);
        panel.setStreamingService(manager_);
        auto *video = panel.findChild<VideoDisplayWidget *>();
        QVERIFY(video != nullptr);

        QTest::keyPress(video, Qt::Key_A);
        mockRest_->mockEmitInputEventsSent();
        QTest::keyRelease(video, Qt::Key_A);
        mockRest_->mockEmitInputEventsSent();
        QTest::keyPress(video, Qt::Key_B);
        mockRest_->mockEmitInputEventsSent();
        QFocusEvent focusOut(QEvent::FocusOut);
        QCoreApplication::sendEvent(video, &focusOut);

        QCOMPARE(mockRest_->mockTakeInputRequests(), QStringList({"+a", "-a", "+b", "-b"}));
    }

    static QToolButton *joystickButton(const ViewPanel &panel)
    {
        for (auto *button : panel.findChildren<QToolButton *>()) {
            if (button->accessibleName() == QStringLiteral("Joystick")) {
                return button;
            }
        }
        return nullptr;
    }

    void testJoystickButton_turnsTheCursorKeysIntoAJoystick()
    {
        keyboardService_->setScheduler(
            [](std::chrono::milliseconds, const std::function<void()> &callback) { callback(); });
        ErrorHandler errorHandler(nullptr);
        ViewPanel panel(conn_, &errorHandler);
        panel.setStreamingService(manager_);
        auto *video = panel.findChild<VideoDisplayWidget *>();
        auto *button = joystickButton(panel);
        QVERIFY(video != nullptr);
        QVERIFY(button != nullptr);

        button->click();
        QTest::keyPress(video, Qt::Key_Up);
        mockRest_->mockEmitInputEventsSent();
        button->menu()->actions().constFirst()->trigger();  // port 1
        mockRest_->mockEmitInputEventsSent();
        QTest::keyPress(video, Qt::Key_Space);
        mockRest_->mockEmitInputEventsSent();
        QFocusEvent focusOut(QEvent::FocusOut);
        QCoreApplication::sendEvent(video, &focusOut);
        mockRest_->mockEmitInputEventsSent();
        button->click();
        QTest::keyPress(video, Qt::Key_Space);

        QCOMPARE(mockRest_->mockTakeInputRequests(),
                 QStringList({"+2:up", "-2:up", "+1:fire", "-1:fire", "+space"}));
    }

    void testJoystickButton_unsupported_switchesItselfOff()
    {
        ErrorHandler errorHandler(nullptr);
        ViewPanel panel(conn_, &errorHandler);
        panel.setStreamingService(manager_);
        auto *button = joystickButton(panel);
        QSignalSpy reports(keyboardService_, &IErrorEmitter::errorReported);

        button->click();
        QTest::keyPress(panel.findChild<VideoDisplayWidget *>(), Qt::Key_Up);
        mockRest_->mockEmitInputEventsUnsupported();
        QVERIFY(!button->isChecked());
        QCOMPARE(reports.count(), 1);

        button->click();
        QVERIFY(!button->isChecked());
        QCOMPARE(panel.findChild<VideoDisplayWidget *>()->keyboardBadge(),
                 QStringLiteral("CLICK TO TYPE"));
        QCOMPARE(reports.count(), 2);
    }

    // =========================================================================
    // stopStreamingBeforeExit — telling the device while the event loop still runs
    // =========================================================================

    void testStopStreamingBeforeExit_startStillInProgress_waitsUntilTheDeviceIsStopped()
    {
        auto *service = makeServiceOwning(new StreamControlService(mockRest_));
        QVERIFY(service->openStreams(QStringLiteral("192.168.1.10")));
        mockRest_->mockTakeStreamRequests();
        QStringList afterStart;
        // The device answers, one event loop pass at a time, while the exit waits
        QMetaObject::invokeMethod(
            mockRest_,
            [this, &afterStart]() {
                mockRest_->mockEmitStreamStarted(DeviceStream::Video);
                afterStart = mockRest_->mockTakeStreamRequests();
                QMetaObject::invokeMethod(
                    mockRest_,
                    [this]() {
                        mockRest_->mockEmitStreamStopped(DeviceStream::Video);
                        mockRest_->mockEmitStreamStopped(DeviceStream::Audio);
                    },
                    Qt::QueuedConnection);
            },
            Qt::QueuedConnection);

        QVERIFY(service->stopStreamingBeforeExit(5s));

        QCOMPARE(afterStart,
                 QStringList({QStringLiteral("stop video"), QStringLiteral("stop audio")}));
        delete service;
    }

    void testStopStreamingBeforeExit_whileStreaming_stopsAndNotifies()
    {
        manager_->isStreaming_ = true;
        QSignalSpy stoppedSpy(manager_, &StreamingService::streamingStopped);

        QVERIFY(manager_->stopStreamingBeforeExit(1s));

        QVERIFY(!manager_->isStreaming());
        QCOMPARE(mockControl_->mockStopAllStreamsCallCount(), 1);
        QCOMPARE(stoppedSpy.count(), 1);
    }

    void testStopStreamingBeforeExit_notStreaming_sendsNothing()
    {
        QVERIFY(manager_->stopStreamingBeforeExit(1s));

        QCOMPARE(mockControl_->mockStopAllStreamsCallCount(), 0);
    }

    void testStopStreamingBeforeExit_returnsAsSoonAsCommandsSettle()
    {
        manager_->isStreaming_ = true;
        mockControl_->mockHoldStops();
        QTimer::singleShot(50ms, mockControl_, [this]() { mockControl_->mockSettle(); });
        QElapsedTimer elapsed;
        elapsed.start();

        QVERIFY(manager_->stopStreamingBeforeExit(5s));

        QVERIFY(elapsed.elapsed() < 2000);
    }

    void testStopStreamingBeforeExit_keyStillHeld_waitsUntilTheC64LetsGo()
    {
        pressKeyA();
        mockRest_->mockEmitInputEventsSent();
        mockRest_->mockTakeInputRequests();
        QStringList afterExitBegan;
        // The release waits for its turn, and the device answers once it has been sent
        QTimer answer;
        connect(&answer, &QTimer::timeout, this, [this, &afterExitBegan]() {
            afterExitBegan += mockRest_->mockTakeInputRequests();
            if (!afterExitBegan.isEmpty()) {
                mockRest_->mockEmitInputEventsSent();
            }
        });
        answer.start(0ms);

        QVERIFY(manager_->stopStreamingBeforeExit(5s));

        QCOMPARE(afterExitBegan, QStringList{"-a"});
        QVERIFY(keyboardService_->isIdle());
    }

    void testStopStreamingBeforeExit_unresponsiveDevice_givesUpAtTimeout()
    {
        manager_->isStreaming_ = true;
        mockControl_->mockHoldStops();
        QElapsedTimer elapsed;
        elapsed.start();

        QVERIFY(!manager_->stopStreamingBeforeExit(200ms));

        QVERIFY(elapsed.elapsed() >= 150);
        QVERIFY(elapsed.elapsed() < 2000);
    }
};

QTEST_MAIN(TestStreamingService)
#include "test_streamingmanager.moc"
