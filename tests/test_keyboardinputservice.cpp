/**
 * @file test_keyboardinputservice.cpp
 * @brief Unit tests for KeyboardInputService, in simulated time.
 *
 * Tests cover the order and pace of key events, what happens when they fail or the device
 * does not support them, letting go of held keys, the joystick, and the keyboard buffer path.
 */

#include "mocks/mockrestclient.h"
#include "services/ierroremitter.h"
#include "services/keyboardinputservice.h"

#include <QKeyEvent>
#include <QSignalSpy>
#include <QtTest>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

using namespace std::chrono_literals;
using joystickcore::Port;

namespace {

/// Time that only passes when a test says so.
class FakeTime
{
public:
    void schedule(std::chrono::milliseconds delay, std::function<void()> callback)
    {
        timers_ << Timer{now_ + delay, std::move(callback)};
    }

    void advance(std::chrono::milliseconds duration)
    {
        now_ += duration;
        for (qsizetype i = 0; i < timers_.size();) {
            if (timers_.at(i).due > now_) {
                ++i;
                continue;
            }
            const Timer timer = timers_.takeAt(i);
            timer.callback();
            i = 0;
        }
    }

private:
    struct Timer
    {
        std::chrono::milliseconds due;
        std::function<void()> callback;
    };

    std::chrono::milliseconds now_{0};
    QList<Timer> timers_;
};

/// What Qt calls the physical Control key
#ifdef Q_OS_MACOS
constexpr int PhysicalControl = Qt::Key_Meta;
constexpr Qt::KeyboardModifier CommandModifier = Qt::ControlModifier;
#else
constexpr int PhysicalControl = Qt::Key_Control;
constexpr Qt::KeyboardModifier CommandModifier = Qt::MetaModifier;
#endif

}  // namespace

class TestKeyboardInputService : public QObject
{
    Q_OBJECT

private:
    bool press(int key, const QString &text = {}, Qt::KeyboardModifiers modifiers = {},
               bool autoRepeat = false)
    {
        QKeyEvent event(QEvent::KeyPress, key, modifiers, text, autoRepeat);
        return service_->handleKeyPress(&event);
    }

    void release(int key, bool autoRepeat = false)
    {
        QKeyEvent event(QEvent::KeyRelease, key, Qt::NoModifier, QString(), autoRepeat);
        service_->handleKeyRelease(&event);
    }

    void type(char letter)
    {
        const QChar character = QLatin1Char(letter);
        press(character.toUpper().unicode(), character);
        release(character.toUpper().unicode());
    }

    /// Lets the device answer and time pass until nothing is left to send.
    void settle()
    {
        for (int i = 0; i < 100 && !service_->isIdle(); ++i) {
            mock_->mockEmitInputEventsSent();
            time_->advance(KeyboardInputService::BatchGap);
        }
        time_->advance(KeyboardInputService::BatchGap);
    }

    /// Makes the service find out that the device has no input command.
    void findUnsupported()
    {
        press(Qt::Key_Shift);
        mock_->mockEmitInputEventsUnsupported();
        time_->advance(KeyboardInputService::BatchGap);
        mock_->mockReset();
        mock_->mockTakeInputRequests();
    }

    std::unique_ptr<FakeTime> time_;
    std::unique_ptr<MockRestClient> mock_;
    std::unique_ptr<KeyboardInputService> service_;

private slots:
    void init()
    {
        time_ = std::make_unique<FakeTime>();
        mock_ = std::make_unique<MockRestClient>();
        mock_->setHost("first-device");
        service_ = std::make_unique<KeyboardInputService>(mock_.get());
        service_->setScheduler(
            [this](std::chrono::milliseconds delay, std::function<void()> callback) {
                time_->schedule(delay, std::move(callback));
            });
    }

    void cleanup()
    {
        service_.reset();
        mock_.reset();
        time_.reset();
    }

    // ========== Order and pace ==========

    void testFirstKey_goesOutAtOnce()
    {
        QVERIFY(press(Qt::Key_A, "a"));
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+a"});
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 0);
        QVERIFY(!service_->isIdle());
    }

    void testNextBatch_waitsForTheAnswer()
    {
        type('a');
        time_->advance(1s);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+a"});
    }

    void testNextBatch_afterALateAnswer_stillWaitsForTheC64ToLook()
    {
        type('a');
        time_->advance(300ms);
        mock_->mockEmitInputEventsSent();
        time_->advance(KeyboardInputService::BatchGap - 1ms);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+a"});

        time_->advance(1ms);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"-a"});
    }

    /// Nothing has to notice a modifier by itself, so it need not delay its key further.
    void testKeyAfterItsModifier_waitsForTheAnswerOnly()
    {
        press(Qt::Key_Up);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+left_shift"});
        mock_->mockEmitInputEventsSent();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+cursor_up_down"});
    }

    void testFastTyping_losesNothing()
    {
        type('h');
        type('e');
        type('l');
        type('l');
        type('o');
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(),
                 QStringList({"+h", "-h +e", "-e +l", "-l", "+l", "-l +o", "-o"}));
        QVERIFY(service_->isIdle());
    }

    void testControlC_holdsControl()
    {
        press(PhysicalControl);
        press(Qt::Key_C, QString(QChar(3)),
#ifdef Q_OS_MACOS
              Qt::MetaModifier
#else
              Qt::ControlModifier
#endif
        );
        release(Qt::Key_C);
        release(PhysicalControl);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList({"+ctrl", "+c", "-c -ctrl"}));
    }

    void testAutoRepeat_isLeftToTheC64()
    {
        press(Qt::Key_Right);
        QVERIFY(press(Qt::Key_Right, {}, {}, true));
        release(Qt::Key_Right, true);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+cursor_left_right"});
    }

    void testKeysNotForTheC64_areNotHandled()
    {
        QVERIFY(!press(Qt::Key_F12));
        QVERIFY(!press(Qt::Key_C, "c", CommandModifier));
        release(Qt::Key_F12);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList());
        QVERIFY(service_->isIdle());
    }

    void testIdle_isAnnouncedOnceEverythingIsAnswered()
    {
        QSignalSpy idle(service_.get(), &KeyboardInputService::idle);
        type('a');
        mock_->mockEmitInputEventsSent();
        time_->advance(KeyboardInputService::BatchGap);
        QCOMPARE(idle.count(), 0);
        mock_->mockEmitInputEventsSent();
        QCOMPARE(idle.count(), 1);
    }

    // ========== Letting go ==========

    void testReleaseAll_deliversWhatWasTypedAndThenLetsGo()
    {
        press(Qt::Key_Shift);
        press(Qt::Key_A, "A", Qt::ShiftModifier);
        service_->releaseAll();
        release(Qt::Key_A);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(),
                 QStringList({"+left_shift", "+a", "-a -left_shift"}));
    }

    void testReleaseAll_nothingHeld_sendsNothing()
    {
        service_->releaseAll();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList());
    }

    void testHostChange_releasesOnTheOldDeviceBeforeAnythingElse()
    {
        press(Qt::Key_A, "a");
        settle();
        mock_->mockTakeInputRequests();

        mock_->setHost("second-device");
        press(Qt::Key_B, "b");
        settle();

        // A request without presses goes to the old device; C64URestClient sees to that
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList({"release_all", "+b"}));
    }

    // ========== Failure ==========

    void testFailure_dropsTheQueueAndStartsAfresh()
    {
        type('a');
        type('b');
        mock_->mockTakeInputRequests();

        mock_->mockEmitInputEventsFailed("The device did not answer in time");
        time_->advance(1s);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList());
        QVERIFY(service_->isIdle());

        type('c');
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList({"release_all", "+c", "-c"}));
    }

    void testFailure_isReportedOncePerEpisode()
    {
        QSignalSpy reports(service_.get(), &IErrorEmitter::errorReported);
        for (int i = 0; i < 3; ++i) {
            type('a');
            mock_->mockEmitInputEventsFailed("no route");
            time_->advance(KeyboardInputService::BatchGap);
        }
        QCOMPARE(reports.count(), 1);
        QCOMPARE(reports.first().at(0).value<ErrorCategory>(), ErrorCategory::Connection);
        QCOMPARE(reports.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
        QVERIFY(reports.first().at(3).toString().contains("no route"));

        type('a');
        settle();
        type('a');
        mock_->mockEmitInputEventsFailed("no route");
        QCOMPARE(reports.count(), 2);
    }

    void testReleaseAll_afterAFailure_triesToReleaseEverything()
    {
        press(Qt::Key_A, "a");
        mock_->mockEmitInputEventsFailed("no route");
        time_->advance(KeyboardInputService::BatchGap);
        mock_->mockTakeInputRequests();

        service_->releaseAll();

        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"release_all"});
    }

    void testEndConnection_failureToRelease_isNotReported()
    {
        QSignalSpy reports(service_.get(), &IErrorEmitter::errorReported);
        press(Qt::Key_A, "a");
        settle();

        service_->endConnection();
        QCOMPARE(mock_->mockTakeInputRequests().last(), QString("-a"));
        mock_->mockEmitInputEventsFailed("gone");

        QCOMPARE(reports.count(), 0);
    }

    // ========== Joystick ==========

    void testJoystick_isOffUntilAskedFor()
    {
        QCOMPARE(service_->joystickPort(), std::nullopt);
        press(Qt::Key_Space, " ");
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+space"});
    }

    void testJoystick_tapOfFire_lastsForAFrame()
    {
        service_->setJoystickPort(Port::Two);
        QVERIFY(press(Qt::Key_Space, " "));
        release(Qt::Key_Space);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:fire"});

        mock_->mockEmitInputEventsSent();
        time_->advance(KeyboardInputService::JoystickGap - 1ms);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList());

        time_->advance(1ms);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"-2:fire"});
        QVERIFY(!service_->isIdle());
        mock_->mockEmitInputEventsSent();
        QVERIFY(service_->isIdle());
    }

    void testJoystick_fireWhileMoving_waitsForTheAnswerOnly()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Right);
        press(Qt::Key_Space, " ");
        release(Qt::Key_Space);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:right"});
        mock_->mockEmitInputEventsSent();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:fire"});
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"-2:fire"});
        release(Qt::Key_Right);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"-2:right"});
    }

    void testJoystick_rollFromLeftToRight_changesOverInOneRequest()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Left);
        press(Qt::Key_Right);
        release(Qt::Key_Left);
        settle();
        release(Qt::Key_Right);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(),
                 QStringList({"+2:left", "-2:left +2:right", "-2:right"}));
    }

    void testJoystick_doesNotWaitForThePaceOfTheKeys()
    {
        service_->setJoystickPort(Port::Two);
        type('a');
        mock_->mockEmitInputEventsSent();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+a"});

        press(Qt::Key_Up);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:up"});
        mock_->mockEmitInputEventsSent();

        // Nor does it hold the keys up any longer
        time_->advance(KeyboardInputService::BatchGap);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"-a"});
    }

    void testJoystick_movesGoBetweenTheKeys()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_A, "a");
        press(Qt::Key_B, "b");
        press(Qt::Key_Up);
        mock_->mockTakeInputRequests();
        mock_->mockEmitInputEventsSent();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:up"});
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+b"});

        release(Qt::Key_B);
        release(Qt::Key_Up);
        press(Qt::Key_C, "c");
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList({"-b", "-2:up", "+c"}));
    }

    void testJoystick_autoRepeat_isIgnored()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Right);
        QVERIFY(press(Qt::Key_Right, {}, {}, true));
        release(Qt::Key_Right, true);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:right"});
    }

    void testJoystick_turnedOnWhileAKeyIsHeld_releasesTheKey()
    {
        press(Qt::Key_Right);
        settle();
        service_->setJoystickPort(Port::Two);
        QVERIFY(press(Qt::Key_Right, {}, {}, true));  // the key is still down
        release(Qt::Key_Right);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(),
                 QStringList({"+cursor_left_right", "-cursor_left_right"}));
    }

    void testJoystick_turnedOffWhileHeld_letsGoAndTypesAgain()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Right);
        press(Qt::Key_Space, " ");
        settle();
        mock_->mockTakeInputRequests();

        service_->setJoystickPort(std::nullopt);
        release(Qt::Key_Right);
        release(Qt::Key_Space);
        type(' ');
        settle();

        QCOMPARE(mock_->mockTakeInputRequests(),
                 QStringList({"-2:right -2:fire", "+space", "-space"}));
    }

    void testJoystick_portChangedWhileHeld_letsGoInTheOldPortFirst()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Right);
        service_->setJoystickPort(Port::One);
        press(Qt::Key_Left);
        release(Qt::Key_Right);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList({"+2:right", "-2:right +1:left"}));
    }

    void testJoystick_samePortAgain_keepsWhatIsHeld()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Right);
        service_->setJoystickPort(Port::Two);
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:right"});
    }

    void testJoystick_releaseAll_letsGoOfStickAndKeysTogether()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_A, "a");
        settle();
        press(Qt::Key_Up);
        press(Qt::Key_Space, " ");
        settle();
        mock_->mockTakeInputRequests();

        service_->releaseAll();
        release(Qt::Key_Up);
        settle();

        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"-a -2:up -2:fire"});
        QVERIFY(service_->isIdle());
    }

    void testJoystick_endConnection_failureToLetGo_isNotReported()
    {
        QSignalSpy reports(service_.get(), &IErrorEmitter::errorReported);
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Space, " ");
        settle();

        service_->endConnection();
        QCOMPARE(mock_->mockTakeInputRequests().last(), QString("-2:fire"));
        mock_->mockEmitInputEventsFailed("gone");

        QCOMPARE(reports.count(), 0);
    }

    void testJoystick_afterAFailure_letsGoOfEverythingFirst()
    {
        QSignalSpy reports(service_.get(), &IErrorEmitter::errorReported);
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Right);
        press(Qt::Key_Space, " ");
        mock_->mockTakeInputRequests();
        mock_->mockEmitInputEventsFailed("no route");
        time_->advance(1s);
        QVERIFY(service_->isIdle());
        QCOMPARE(reports.count(), 1);
        release(Qt::Key_Space);

        press(Qt::Key_Space, " ");
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"release_all"});
        mock_->mockEmitInputEventsSent();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList());
        time_->advance(KeyboardInputService::JoystickGap);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+2:fire"});
    }

    void testJoystick_hostChange_letsGoOnTheOldDeviceFirst()
    {
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Right);
        settle();
        mock_->mockTakeInputRequests();

        mock_->setHost("second-device");
        press(Qt::Key_Space, " ");
        settle();

        QCOMPARE(mock_->mockTakeInputRequests(), QStringList({"release_all", "+2:fire"}));
    }

    void testJoystick_unsupported_turnsItselfOffAndKeysTypeAgain()
    {
        QSignalSpy unavailable(service_.get(), &KeyboardInputService::joystickUnavailable);
        QSignalSpy reports(service_.get(), &IErrorEmitter::errorReported);
        service_->setJoystickPort(Port::Two);
        press(Qt::Key_Space, " ");
        mock_->mockEmitInputEventsUnsupported();
        release(Qt::Key_Space);

        QCOMPARE(unavailable.count(), 1);
        QCOMPARE(reports.count(), 1);
        QCOMPARE(reports.first().at(1).value<ErrorSeverity>(), ErrorSeverity::Warning);
        QCOMPARE(service_->joystickPort(), std::nullopt);
        QVERIFY(service_->isIdle());
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 0);

        type(' ');
        QCOMPARE(mock_->mockLastWriteMemData(), QByteArray(1, 1));
        QCOMPARE(reports.count(), 1);
    }

    void testJoystick_turnedOnWhereItIsKnownToBeUnsupported_staysOffAndSaysWhy()
    {
        findUnsupported();
        QSignalSpy unavailable(service_.get(), &KeyboardInputService::joystickUnavailable);
        QSignalSpy reports(service_.get(), &IErrorEmitter::errorReported);

        service_->setJoystickPort(Port::Two);

        QCOMPARE(service_->joystickPort(), std::nullopt);
        QCOMPARE(unavailable.count(), 1);
        QCOMPARE(reports.count(), 1);

        // Another device may have it
        mock_->setHost("second-device");
        service_->setJoystickPort(Port::Two);
        QCOMPARE(service_->joystickPort(), std::optional(Port::Two));
        QCOMPARE(reports.count(), 1);
    }

    // ========== Devices without the command ==========

    void testUnsupported_typesWhatWasWaitingIntoTheKeyboardBuffer()
    {
        QSignalSpy sent(service_.get(), &KeyboardInputService::keySent);
        QSignalSpy reports(service_.get(), &IErrorEmitter::errorReported);
        QSignalSpy idle(service_.get(), &KeyboardInputService::idle);
        type('a');
        type('b');

        mock_->mockEmitInputEventsUnsupported();

        QCOMPARE(sent.count(), 2);
        QCOMPARE(sent.at(0).first().value<quint8>(), quint8('A'));
        QCOMPARE(sent.at(1).first().value<quint8>(), quint8('B'));
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 2);
        QCOMPARE(reports.count(), 0);
        QCOMPARE(idle.count(), 1);
        time_->advance(1s);
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+a"});
    }

    void testUnsupported_isRememberedForTheConnection()
    {
        findUnsupported();
        type('a');
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList());
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 2);

        service_->beginConnection();
        type('a');
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+a"});
    }

    void testUnsupported_isForgottenForAnotherDevice()
    {
        findUnsupported();
        mock_->setHost("second-device");
        type('a');
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList{"+a"});
    }

    void testAnswerFromBeforeANewConnection_saysNothingAboutIt()
    {
        type('a');
        service_->beginConnection();
        mock_->mockEmitInputEventsUnsupported();
        settle();
        type('b');
        settle();
        QCOMPARE(mock_->mockTakeInputRequests(), QStringList({"+a", "-a", "+b", "-b"}));
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 0);
    }

    void testUnsupported_hostAutoRepeatRepeatsTheKey()
    {
        findUnsupported();
        QSignalSpy sent(service_.get(), &KeyboardInputService::keySent);
        press(Qt::Key_Right);
        press(Qt::Key_Right, {}, {}, true);
        time_->advance(KeyboardInputService::BufferGap);
        QCOMPARE(sent.count(), 2);
    }

    void testUnsupported_fastTypingGoesInOneBlock()
    {
        findUnsupported();
        type('a');
        QCOMPARE(mock_->mockLastWriteMemAddress(), QString("00c6"));
        QCOMPARE(mock_->mockLastWriteMemData(), QByteArray(1, 1));
        type('b');
        type('c');
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 2);

        time_->advance(KeyboardInputService::BufferGap);

        QCOMPARE(mock_->mockGetWriteMemCallCount(), 4);
        QCOMPARE(mock_->mockLastWriteMemData(), QByteArray(1, 2));
    }

    void testUnsupported_petsciiOfKeys_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("modifiers");
        QTest::addColumn<int>("petscii");
        const int plain = int(Qt::NoModifier);
        QTest::newRow("Return") << int(Qt::Key_Return) << "" << plain << 13;
        QTest::newRow("Backspace") << int(Qt::Key_Backspace) << "" << plain << 20;
        QTest::newRow("Delete") << int(Qt::Key_Delete) << "" << plain << 20;
        QTest::newRow("Home") << int(Qt::Key_Home) << "" << plain << 19;
        QTest::newRow("Shift+Home") << int(Qt::Key_Home) << "" << int(Qt::ShiftModifier) << 147;
        QTest::newRow("Up") << int(Qt::Key_Up) << "" << plain << 145;
        QTest::newRow("Down") << int(Qt::Key_Down) << "" << plain << 17;
        QTest::newRow("Left") << int(Qt::Key_Left) << "" << plain << 157;
        QTest::newRow("Right") << int(Qt::Key_Right) << "" << plain << 29;
        QTest::newRow("F1") << int(Qt::Key_F1) << "" << plain << 133;
        QTest::newRow("F2") << int(Qt::Key_F2) << "" << plain << 137;
        QTest::newRow("F3") << int(Qt::Key_F3) << "" << plain << 134;
        QTest::newRow("F4") << int(Qt::Key_F4) << "" << plain << 138;
        QTest::newRow("F5") << int(Qt::Key_F5) << "" << plain << 135;
        QTest::newRow("F6") << int(Qt::Key_F6) << "" << plain << 139;
        QTest::newRow("F7") << int(Qt::Key_F7) << "" << plain << 136;
        QTest::newRow("F8") << int(Qt::Key_F8) << "" << plain << 140;
        QTest::newRow("Escape") << int(Qt::Key_Escape) << "" << plain << 3;
        QTest::newRow("Insert") << int(Qt::Key_Insert) << "" << plain << 148;
        QTest::newRow("a") << int(Qt::Key_A) << "a" << plain << 65;
        QTest::newRow("A") << int(Qt::Key_A) << "A" << int(Qt::ShiftModifier) << 65;
        QTest::newRow("quote") << int(Qt::Key_QuoteDbl) << "\"" << int(Qt::ShiftModifier) << 34;
        QTest::newRow("pound") << int(Qt::Key_sterling) << QString(QChar(0xa3)) << plain << 92;
    }

    void testUnsupported_petsciiOfKeys()
    {
        QFETCH(int, key);
        QFETCH(QString, text);
        QFETCH(int, modifiers);
        QFETCH(int, petscii);
        findUnsupported();
        QSignalSpy sent(service_.get(), &KeyboardInputService::keySent);

        QVERIFY(press(key, text, Qt::KeyboardModifiers::fromInt(modifiers)));

        QCOMPARE(sent.count(), 1);
        QCOMPARE(int(sent.first().first().value<quint8>()), petscii);
    }

    void testUnsupported_keysWithoutACharacter_areNotHandled()
    {
        findUnsupported();
        QVERIFY(!press(Qt::Key_F12));
        QVERIFY(!press(Qt::Key_PageUp));
        QVERIFY(!press(Qt::Key_Shift));
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 0);
    }

    // ========== Keyboard buffer ==========

    void testSendPetscii_writesTheCharacterAndThenTheLength()
    {
        QSignalSpy sent(service_.get(), &KeyboardInputService::keySent);

        service_->sendPetscii(42);

        QCOMPARE(mock_->mockGetWriteMemCallCount(), 2);
        QCOMPARE(mock_->mockLastWriteMemAddress(), QString("00c6"));
        QCOMPARE(mock_->mockLastWriteMemData(), QByteArray(1, 1));
        QCOMPARE(sent.count(), 1);
        QCOMPARE(sent.first().first().value<quint8>(), quint8(42));
    }

    void testSendText_sendsUppercasePetsciiTenCharactersAtATime()
    {
        QSignalSpy sent(service_.get(), &KeyboardInputService::keySent);

        service_->sendText("ab0123456789");
        QCOMPARE(sent.count(), 1);
        time_->advance(KeyboardInputService::BufferGap);
        QCOMPARE(sent.count(), 11);
        time_->advance(KeyboardInputService::BufferGap);

        QByteArray petscii;
        for (const QList<QVariant> &arguments : sent) {
            petscii.append(static_cast<char>(arguments.first().value<quint8>()));
        }
        QCOMPARE(petscii, QByteArray("AB0123456789"));
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 6);
    }

    void testSendText_empty_writesNothing()
    {
        service_->sendText("");
        QCOMPARE(mock_->mockGetWriteMemCallCount(), 0);
    }

    // ========== Without a REST client ==========

    void testNoRestClient_keyPressIsReported()
    {
        KeyboardInputService service(nullptr);
        QSignalSpy reports(&service, &IErrorEmitter::errorReported);
        QSignalSpy sent(&service, &KeyboardInputService::keySent);

        QKeyEvent down(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, "a");
        service.handleKeyPress(&down);
        QKeyEvent up(QEvent::KeyRelease, Qt::Key_A, Qt::NoModifier, "a");
        service.handleKeyRelease(&up);
        service.releaseAll();

        QCOMPARE(reports.count(), 1);
        QVERIFY(reports.first().at(3).toString().contains("REST client"));
        QCOMPARE(sent.count(), 0);
    }
};

QTEST_MAIN(TestKeyboardInputService)
#include "test_keyboardinputservice.moc"
