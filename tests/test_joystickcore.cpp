/**
 * @file test_joystickcore.cpp
 * @brief Unit tests for following the keys that work a joystick, and for pacing its moves.
 *
 * Events are written as words: "+2:fire" presses fire in port 2 and "-1:up" releases up in
 * port 1.
 */

#include "core/joystickcore.h"

#include <QtTest>

namespace {

using joystickcore::Input;
using joystickcore::KeyTracker;
using joystickcore::Move;
using joystickcore::MoveQueue;
using joystickcore::Part;
using joystickcore::Port;

constexpr Move ToUp{Part::Vertical, -1};
constexpr Move ToLeft{Part::Horizontal, -1};
constexpr Move ToRight{Part::Horizontal, 1};
constexpr Move ToCentre{Part::Horizontal, 0};
constexpr Move FireDown{Part::Fire, 1};
constexpr Move FireUp{Part::Fire, 0};

/// Takes what can go now, and describes it.
QString take(MoveQueue &queue)
{
    QStringList words;
    for (const c64inputcore::InputEvent &event : queue.takeNext()) {
        const bool isPress = event.kind == c64inputcore::InputEvent::Kind::Press;
        words << QStringLiteral("%1%2:%3")
                     .arg(isPress ? QLatin1Char('+') : QLatin1Char('-'))
                     .arg(event.joystickPort)
                     .arg(event.key);
    }
    return words.join(QLatin1Char(' '));
}

/// Takes everything, with a game seeing each request before the next.
QStringList takeAll(MoveQueue &queue)
{
    QStringList requests;
    while (!queue.isEmpty()) {
        queue.noteSeen(queue.latestRequest());
        requests << take(queue);
    }
    return requests;
}

}  // namespace

class TestJoystickCore : public QObject
{
    Q_OBJECT

private slots:
    void testPortFromInt_fallsBackToTheDefault()
    {
        QCOMPARE(joystickcore::portFromInt(1), Port::One);
        QCOMPARE(joystickcore::portFromInt(2), Port::Two);
        QCOMPARE(joystickcore::portFromInt(0), Port::Two);
        QCOMPARE(joystickcore::portFromInt(7), Port::Two);
    }

    // ========== KeyTracker ==========

    void testTracker_directionsAndFireCombine()
    {
        KeyTracker tracker;
        QCOMPARE(tracker.press(1, Input::Up), QList<Move>{ToUp});
        QCOMPARE(tracker.press(2, Input::Right), QList<Move>{ToRight});
        QCOMPARE(tracker.press(3, Input::Fire), QList<Move>{FireDown});
        QCOMPARE(tracker.release(1), QList<Move>({{Part::Vertical, 0}}));
        QCOMPARE(tracker.release(3), QList<Move>{FireUp});
        QCOMPARE(tracker.release(2), QList<Move>{ToCentre});
    }

    void testTracker_ofOppositeDirections_theLatestCounts()
    {
        KeyTracker tracker;
        tracker.press(1, Input::Left);
        QCOMPARE(tracker.press(2, Input::Right), QList<Move>{ToRight});
        QCOMPARE(tracker.release(2), QList<Move>{ToLeft});
        QCOMPARE(tracker.press(2, Input::Right), QList<Move>{ToRight});
        QCOMPARE(tracker.release(1), QList<Move>());
        QCOMPARE(tracker.release(2), QList<Move>{ToCentre});
    }

    void testTracker_twoKeysForOneDirection_holdItUntilBothAreUp()
    {
        KeyTracker tracker;
        tracker.press(1, Input::Left);
        QCOMPARE(tracker.press(2, Input::Left), QList<Move>());
        QCOMPARE(tracker.release(1), QList<Move>());
        QCOMPARE(tracker.release(2), QList<Move>{ToCentre});
    }

    void testTracker_keyThatWentUpUnseen_isPressedAgain()
    {
        KeyTracker tracker;
        tracker.press(1, Input::Fire);
        QCOMPARE(tracker.press(1, Input::Fire), QList<Move>({FireUp, FireDown}));
    }

    void testTracker_unknownKey_isIgnored()
    {
        KeyTracker tracker;
        QCOMPARE(tracker.release(1), QList<Move>());
    }

    void testTracker_releaseAll_letsGoOfWhatIsHeldOnly()
    {
        KeyTracker tracker;
        tracker.press(1, Input::Up);
        tracker.press(2, Input::Fire);
        QCOMPARE(tracker.releaseAll(), QList<Move>({{Part::Vertical, 0}, FireUp}));
        QCOMPARE(tracker.releaseAll(), QList<Move>());
        QCOMPARE(tracker.release(1), QList<Move>());
    }

    // ========== MoveQueue ==========

    void testQueue_partsThatDoNotConflict_goTogether()
    {
        MoveQueue queue;
        queue.add(Port::Two, {ToUp, ToRight, FireDown});
        QCOMPARE(take(queue), QString("+2:up +2:right +2:fire"));
        QVERIFY(queue.isEmpty());
        QVERIFY(queue.holdsAnything());
    }

    void testQueue_tap_isNotReleasedBeforeItWasSeen()
    {
        MoveQueue queue;
        queue.add(Port::Two, {FireDown, FireUp});
        QCOMPARE(take(queue), QString("+2:fire"));
        QCOMPARE(take(queue), QString());
        QVERIFY(queue.hasUnseen());

        queue.noteSeen(queue.latestRequest());

        QVERIFY(!queue.hasUnseen());
        QCOMPARE(take(queue), QString("-2:fire"));
        QVERIFY(!queue.holdsAnything());
    }

    void testQueue_anotherPart_doesNotWaitForTheOneThatMoved()
    {
        MoveQueue queue;
        queue.add(Port::Two, {ToRight});
        QCOMPARE(take(queue), QString("+2:right"));
        queue.add(Port::Two, {FireDown});
        QCOMPARE(take(queue), QString("+2:fire"));
    }

    void testQueue_eachPartWaitsForItsOwnMoveOnly()
    {
        MoveQueue queue;
        queue.add(Port::Two, {ToRight});
        QCOMPARE(take(queue), QString("+2:right"));
        const quint64 request = queue.latestRequest();
        queue.add(Port::Two, {FireDown});
        QCOMPARE(take(queue), QString("+2:fire"));
        queue.add(Port::Two, {ToCentre, FireUp});
        queue.noteSeen(request);
        QCOMPARE(take(queue), QString("-2:right"));
        QCOMPARE(take(queue), QString());
    }

    void testQueue_movesDoNotOvertakeEachOther()
    {
        MoveQueue queue;
        queue.add(Port::Two, {ToRight, ToCentre, FireDown});
        QCOMPARE(takeAll(queue), QStringList({"+2:right", "-2:right +2:fire"}));
    }

    void testQueue_oppositeDirections_changeOverInOneRequest()
    {
        MoveQueue queue;
        queue.add(Port::Two, {ToLeft, ToRight});
        QCOMPARE(takeAll(queue), QStringList({"+2:left", "-2:left +2:right"}));
    }

    void testQueue_fallenBehind_keepsEveryShot()
    {
        MoveQueue queue;
        queue.add(Port::Two, {FireDown, FireUp, FireDown, FireUp, FireDown, FireUp});
        QCOMPARE(takeAll(queue),
                 QStringList({"+2:fire", "-2:fire", "+2:fire", "-2:fire", "+2:fire", "-2:fire"}));
    }

    void testQueue_fallenBehind_replaysTheLatestDirectionsOnly_data()
    {
        QTest::addColumn<QList<Move>>("moves");
        QTest::addColumn<QStringList>("requests");
        // Right was sent before
        QTest::newRow("release and press again")
            << QList<Move>{ToCentre, ToRight} << QStringList{"-2:right", "+2:right"};
        QTest::newRow("around and back") << QList<Move>{ToLeft, ToCentre, ToRight, ToLeft, ToCentre}
                                         << QStringList{"-2:right +2:left", "-2:left"};
        QTest::newRow("what is left is where the stick is")
            << QList<Move>{ToCentre, ToRight, ToCentre} << QStringList{"-2:right"};
        QTest::newRow("shots on the way are kept")
            << QList<Move>{ToCentre, FireDown, ToLeft, FireUp, ToCentre, ToRight}
            << QStringList{"+2:fire", "-2:fire -2:right", "+2:right"};
    }

    void testQueue_fallenBehind_replaysTheLatestDirectionsOnly()
    {
        QFETCH(QList<Move>, moves);
        QFETCH(QStringList, requests);
        MoveQueue queue;
        queue.add(Port::Two, {ToRight});
        QCOMPARE(take(queue), QString("+2:right"));
        for (const Move &move : moves) {
            queue.add(Port::Two, {move});
        }
        QCOMPARE(takeAll(queue), requests);
    }

    void testQueue_portsAreIndependentButKeepTheirOrder()
    {
        MoveQueue queue;
        queue.add(Port::Two, {ToLeft});
        QCOMPARE(take(queue), QString("+2:left"));
        queue.add(Port::Two, {ToCentre});
        queue.add(Port::One, {ToLeft});
        QCOMPARE(take(queue), QString());
        QCOMPARE(takeAll(queue), QStringList{"-2:left +1:left"});
    }

    void testQueue_afterReleaseAll_pressesOnlyOnceThatWasSeen()
    {
        MoveQueue queue;
        queue.add(Port::Two, {FireDown});
        QCOMPARE(take(queue), QString("+2:fire"));
        queue.clear();
        QVERIFY(!queue.holdsAnything());

        queue.noteReleaseAll();
        queue.add(Port::Two, {FireDown});

        QCOMPARE(take(queue), QString());
        QCOMPARE(takeAll(queue), QStringList{"+2:fire"});
    }

    void testQueue_noteSeen_neverGoesBack()
    {
        MoveQueue queue;
        queue.add(Port::Two, {FireDown});
        QCOMPARE(take(queue), QString("+2:fire"));
        queue.noteSeen(queue.latestRequest());
        queue.noteSeen(0);
        QVERIFY(!queue.hasUnseen());
    }
};

QTEST_MAIN(TestJoystickCore)
#include "test_joystickcore.moc"
