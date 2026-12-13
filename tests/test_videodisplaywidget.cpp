/**
 * @file test_videodisplaywidget.cpp
 * @brief Unit tests for VideoDisplayWidget property accessors and signal emission.
 *
 * Tests verify:
 * - Construction does not crash
 * - Default scaling mode is Integer
 * - setScalingMode() stores and returns mode, emits scalingModeChanged
 * - the playback mode decides when a frame appears, in simulated time
 * - clear() resets hasFrame state (currentFrame() returns null)
 * - sizeHint() returns PAL dimensions by default
 * - videoFormat() defaults to Unknown after construction
 * - placeholder lines are stored and the placeholder screen renders
 * - keyboardFocusChanged follows focus in/out
 * - key presses and releases are forwarded, but Escape is left for a full-screen window
 *   and Tab moves the focus
 * - losing focus and hiding abandon the keys held
 */

#include "ui/videodisplaywidget.h"

#include <QLineEdit>
#include <QSignalSpy>
#include <QVBoxLayout>
#include <QtTest>

namespace {

using playbackcore::Mode;
using VideoFormat = VideoStreamReceiverService::VideoFormat;

constexpr double SmoothDelayMs = playbackcore::timing(Mode::Smooth).videoDelayMs;

/// A display whose time only passes when a test says so.
struct DisplayFixture
{
    DisplayFixture()
    {
        widget.setClock([this]() { return nowMs; });
    }

    void receive(int number, VideoFormat format = VideoFormat::PAL)
    {
        widget.displayFrame(QByteArray(1, static_cast<char>(number)), static_cast<quint16>(number),
                            format);
    }

    /// Returns the number of the frame on display, or -1 if there is none.
    [[nodiscard]] int shownFrame() const
    {
        const QImage image = widget.currentFrame();
        return image.isNull() ? -1 : qBlue(image.pixel(0, 0));
    }

    double nowMs = 0.0;
    VideoDisplayWidget widget;
};

}  // namespace

class TestVideoDisplayWidget : public QObject
{
    Q_OBJECT

private slots:

    void testConstruct_doesNotCrash()
    {
        VideoDisplayWidget widget;
        QVERIFY(true);
    }

    void testConstruct_defaultScalingMode_isInteger()
    {
        VideoDisplayWidget widget;
        QCOMPARE(widget.scalingMode(), VideoDisplayWidget::ScalingMode::Integer);
    }

    void testSetScalingMode_Sharp_storesMode()
    {
        VideoDisplayWidget widget;
        widget.setScalingMode(VideoDisplayWidget::ScalingMode::Sharp);
        QCOMPARE(widget.scalingMode(), VideoDisplayWidget::ScalingMode::Sharp);
    }

    void testSetScalingMode_Smooth_storesMode()
    {
        VideoDisplayWidget widget;
        widget.setScalingMode(VideoDisplayWidget::ScalingMode::Smooth);
        QCOMPARE(widget.scalingMode(), VideoDisplayWidget::ScalingMode::Smooth);
    }

    void testSetScalingMode_Integer_storesMode()
    {
        VideoDisplayWidget widget;
        widget.setScalingMode(VideoDisplayWidget::ScalingMode::Sharp);
        widget.setScalingMode(VideoDisplayWidget::ScalingMode::Integer);
        QCOMPARE(widget.scalingMode(), VideoDisplayWidget::ScalingMode::Integer);
    }

    void testSetScalingMode_emitsScalingModeChanged()
    {
        VideoDisplayWidget widget;
        QSignalSpy spy(&widget, &VideoDisplayWidget::scalingModeChanged);

        widget.setScalingMode(VideoDisplayWidget::ScalingMode::Sharp);

        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).value<VideoDisplayWidget::ScalingMode>(),
                 VideoDisplayWidget::ScalingMode::Sharp);
    }

    // =========================================================================
    // Playback mode — when a frame appears
    // =========================================================================

    void testLowLatency_showsAFrameOnArrival()
    {
        DisplayFixture display;
        display.widget.setPlaybackMode(Mode::LowLatency);

        display.receive(1);

        QCOMPARE(display.shownFrame(), 1);
        QCOMPARE(display.widget.playoutStats().waitingFrames, 0);
    }

    void testSmooth_isTheDefaultAndHoldsFramesBack()
    {
        DisplayFixture display;

        display.receive(1);
        QCOMPARE(display.shownFrame(), -1);
        QCOMPARE(display.widget.playoutStats().waitingFrames, 1);

        display.nowMs = SmoothDelayMs + 5.0;
        display.receive(15);

        QCOMPARE(display.shownFrame(), 1);
        QCOMPARE(display.widget.playoutStats().waitingFrames, 1);
    }

    void testSwitchToLowLatency_showsWhatWasWaiting()
    {
        DisplayFixture display;
        display.receive(1);
        display.receive(2);

        display.widget.setPlaybackMode(Mode::LowLatency);

        QCOMPARE(display.shownFrame(), 2);
        QCOMPARE(display.widget.playoutStats().waitingFrames, 0);
    }

    void testFormat_changesWithTheDisplayedFrameNotOnArrival()
    {
        DisplayFixture display;
        QSignalSpy formats(&display.widget, &VideoDisplayWidget::formatChanged);

        display.receive(1, VideoFormat::NTSC);
        QCOMPARE(display.widget.videoFormat(), VideoFormat::Unknown);

        display.widget.setPlaybackMode(Mode::LowLatency);

        QCOMPARE(display.widget.videoFormat(), VideoFormat::NTSC);
        QCOMPARE(formats.count(), 1);
        QCOMPARE(display.widget.sizeHint().height(), VideoDisplayWidget::NtscHeight);

        display.receive(2, VideoFormat::Unknown);
        QCOMPARE(display.widget.currentFrame().height(), VideoDisplayWidget::NtscHeight);
    }

    void testClear_forgetsWaitingFrames()
    {
        DisplayFixture display;
        display.receive(1);

        display.widget.clear();
        display.nowMs = 2 * SmoothDelayMs;
        display.receive(2);

        QCOMPARE(display.shownFrame(), -1);
        QCOMPARE(display.widget.playoutStats().waitingFrames, 1);
    }

    void testClear_doesNotCrash()
    {
        VideoDisplayWidget widget;
        widget.clear();
        QVERIFY(true);
    }

    void testClear_currentFrame_isNull()
    {
        VideoDisplayWidget widget;
        widget.clear();
        QVERIFY(widget.currentFrame().isNull());
    }

    void testSizeHint_PAL_returnsExpectedHeight()
    {
        VideoDisplayWidget widget;
        // Default format is Unknown, which falls back to PAL height
        QCOMPARE(widget.sizeHint().height(), VideoDisplayWidget::PalHeight);
    }

    void testVideoFormat_defaultIsUnknown()
    {
        VideoDisplayWidget widget;
        QCOMPARE(widget.videoFormat(), VideoStreamReceiverService::VideoFormat::Unknown);
    }

    // =========================================================================
    // Placeholder C64 screen
    // =========================================================================

    void testPlaceholderLines_defaultEmpty()
    {
        VideoDisplayWidget widget;
        QVERIFY(widget.placeholderLines().isEmpty());
    }

    void testSetPlaceholderLines_storesLines()
    {
        VideoDisplayWidget widget;
        const QStringList lines{"    **** R64U VIDEO ****", "", "READY."};
        widget.setPlaceholderLines(lines);
        QCOMPARE(widget.placeholderLines(), lines);
    }

    void testGrab_withoutFrame_rendersPlaceholder()
    {
        VideoDisplayWidget widget;
        widget.resize(768, 544);
        widget.setPlaceholderLines({"NO DEVICE CONNECTED.", "", "READY."});
        const QPixmap pixmap = widget.grab();
        QVERIFY(!pixmap.isNull());
        QCOMPARE(pixmap.size(), QSize(768, 544));
    }

    // =========================================================================
    // Keyboard focus
    // =========================================================================

    void testFocusInAndOut_emitKeyboardFocusChanged()
    {
        VideoDisplayWidget widget;
        QSignalSpy spy(&widget, &VideoDisplayWidget::keyboardFocusChanged);

        QFocusEvent focusIn(QEvent::FocusIn);
        QCoreApplication::sendEvent(&widget, &focusIn);
        QFocusEvent focusOut(QEvent::FocusOut);
        QCoreApplication::sendEvent(&widget, &focusOut);

        QCOMPARE(spy.count(), 2);
        QCOMPARE(spy.at(0).at(0).toBool(), true);
        QCOMPARE(spy.at(1).at(0).toBool(), false);
    }

    void testMouseClick_givesFocusAndEmitsKeyboardFocusChanged()
    {
        // Another widget owns focus first, so the click has to take it.
        QWidget host;
        auto *layout = new QVBoxLayout(&host);
        auto *other = new QLineEdit(&host);
        auto *video = new VideoDisplayWidget(&host);
        layout->addWidget(other);
        layout->addWidget(video);
        host.resize(400, 320);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        host.activateWindow();
        other->setFocus();
        QCoreApplication::processEvents();
        QVERIFY(other->hasFocus());
        QVERIFY(!video->hasFocus());

        QSignalSpy spy(video, &VideoDisplayWidget::keyboardFocusChanged);
        QTest::mouseClick(video, Qt::LeftButton, Qt::NoModifier, video->rect().center());
        QCoreApplication::processEvents();

        QVERIFY(video->hasFocus());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toBool(), true);

        // A second click on the already focused widget is idempotent
        QTest::mouseClick(video, Qt::LeftButton, Qt::NoModifier, video->rect().center());
        QCoreApplication::processEvents();
        QCOMPARE(spy.count(), 1);
    }

    void testKeyboardBadge_saysWhatTheKeysDo()
    {
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        auto *video = new VideoDisplayWidget(&window);
        auto *other = new QLineEdit(&window);
        layout->addWidget(video);
        layout->addWidget(other);
        window.show();
        window.activateWindow();
        other->setFocus();
        QTRY_VERIFY(other->hasFocus());
        QCOMPARE(video->keyboardBadge(), QString("CLICK TO TYPE"));
        video->setJoystickPort(joystickcore::Port::One);
        QCOMPARE(video->keyboardBadge(), QString("CLICK TO PLAY"));

        video->setFocus();
        QTRY_VERIFY(video->hasFocus());
        QCOMPARE(video->keyboardBadge(), QString("JOYSTICK 1"));
        const QImage playing = video->grab().toImage();
        video->setJoystickPort(std::nullopt);
        QCOMPARE(video->keyboardBadge(), QString("KEYS TO C64"));
        QVERIFY(video->grab().toImage() != playing);
    }

    void testJoystickKeys_areForwardedInsteadOfMovingTheFocus()
    {
        VideoDisplayWidget widget;
        QSignalSpy pressed(&widget, &VideoDisplayWidget::keyPressed);
        for (const int key :
             {Qt::Key_Up, Qt::Key_Down, Qt::Key_Left, Qt::Key_Right, Qt::Key_Space}) {
            QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
            QCoreApplication::sendEvent(&widget, &event);
            QVERIFY(event.isAccepted());
        }
        QCOMPARE(pressed.count(), 5);
    }

    void testKeyPress_escapeInFullScreen_isLeftForTheWindow()
    {
        VideoDisplayWidget widget;
        widget.setWindowState(Qt::WindowFullScreen);
        QSignalSpy spy(&widget, &VideoDisplayWidget::keyPressed);

        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(&widget, &escape);

        QVERIFY(!escape.isAccepted());
        QCOMPARE(spy.count(), 0);
    }

    void testKeyPress_escapeInAWindow_isForwarded()
    {
        VideoDisplayWidget widget;
        QSignalSpy spy(&widget, &VideoDisplayWidget::keyPressed);

        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(&widget, &escape);

        QVERIFY(escape.isAccepted());
        QCOMPARE(spy.count(), 1);
    }

    void testKeyRelease_isForwarded()
    {
        VideoDisplayWidget widget;
        QSignalSpy pressed(&widget, &VideoDisplayWidget::keyPressed);
        QSignalSpy released(&widget, &VideoDisplayWidget::keyReleased);

        QKeyEvent key(QEvent::KeyRelease, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
        QCoreApplication::sendEvent(&widget, &key);

        QVERIFY(key.isAccepted());
        QCOMPARE(released.count(), 1);
        QCOMPARE(pressed.count(), 0);
    }

    void testFocusOut_abandonsTheKeysHeld()
    {
        VideoDisplayWidget widget;
        QSignalSpy abandoned(&widget, &VideoDisplayWidget::keysAbandoned);

        QFocusEvent focusIn(QEvent::FocusIn);
        QCoreApplication::sendEvent(&widget, &focusIn);
        QCOMPARE(abandoned.count(), 0);

        QFocusEvent focusOut(QEvent::FocusOut);
        QCoreApplication::sendEvent(&widget, &focusOut);
        QCOMPARE(abandoned.count(), 1);
    }

    void testHide_abandonsTheKeysHeld()
    {
        VideoDisplayWidget widget;
        widget.show();
        QSignalSpy abandoned(&widget, &VideoDisplayWidget::keysAbandoned);

        widget.hide();

        QVERIFY(abandoned.count() >= 1);
    }

    void testTab_movesTheFocusInsteadOfGoingToTheC64()
    {
        QWidget window;
        auto *layout = new QVBoxLayout(&window);
        auto *video = new VideoDisplayWidget(&window);
        auto *next = new QLineEdit(&window);
        layout->addWidget(video);
        layout->addWidget(next);
        window.show();
        window.activateWindow();
        video->setFocus();
        QTRY_VERIFY(video->hasFocus());
        QSignalSpy pressed(video, &VideoDisplayWidget::keyPressed);

        QTest::keyClick(video, Qt::Key_Tab);

        QVERIFY(next->hasFocus());
        QCOMPARE(pressed.count(), 0);
    }

    void testKeyPress_otherKeysAreAcceptedAndForwarded()
    {
        VideoDisplayWidget widget;
        QSignalSpy spy(&widget, &VideoDisplayWidget::keyPressed);

        QKeyEvent key(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
        QCoreApplication::sendEvent(&widget, &key);

        QVERIFY(key.isAccepted());
        QCOMPARE(spy.count(), 1);
    }
};

QTEST_MAIN(TestVideoDisplayWidget)
#include "test_videodisplaywidget.moc"
