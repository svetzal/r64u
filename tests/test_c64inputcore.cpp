/**
 * @file test_c64inputcore.cpp
 * @brief Unit tests for following held keys and cutting key events into batches.
 *
 * Events are written as words: "+a" presses, "-a" releases, "!restore" taps and
 * "release_all" releases all.
 */

#include "core/c64inputcore.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

#include <optional>

namespace {

using c64inputcore::InputEvent;
using c64inputcore::KeyStroke;
using c64inputcore::KeyTracker;
using Kind = InputEvent::Kind;

// Host keys
constexpr quint64 HostShift = 100;
constexpr quint64 HostRightShift = 101;
constexpr quint64 HostControl = 102;
constexpr quint64 HostAlt = 103;

InputEvent parseEvent(const QString &word)
{
    if (word == QLatin1String("release_all")) {
        return {};
    }
    const QChar sign = word.front();
    const Kind kind = sign == QLatin1Char('+')   ? Kind::Press
                      : sign == QLatin1Char('-') ? Kind::Release
                                                 : Kind::Tap;
    return {kind, word.mid(1)};
}

QList<InputEvent> parseEvents(const QString &words)
{
    QList<InputEvent> events;
    for (const QString &word : words.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        events << parseEvent(word);
    }
    return events;
}

QString describe(const QList<InputEvent> &events)
{
    QStringList words;
    for (const InputEvent &event : events) {
        switch (event.kind) {
        case Kind::Press:
            words << QLatin1Char('+') + event.key;
            break;
        case Kind::Release:
            words << QLatin1Char('-') + event.key;
            break;
        case Kind::Tap:
            words << QLatin1Char('!') + event.key;
            break;
        case Kind::ReleaseAll:
            words << QStringLiteral("release_all");
            break;
        }
    }
    return words.join(QLatin1Char(' '));
}

KeyStroke stroke(const char *key, std::optional<bool> shift = std::nullopt)
{
    KeyStroke result;
    result.key = QLatin1String(key);
    result.shift = shift;
    return result;
}

/// A tracker that speaks in words.
struct Typist
{
    QString down(quint64 hostKey, const KeyStroke &what, bool hostShift = false)
    {
        return describe(tracker.press(hostKey, what, hostShift));
    }
    QString up(quint64 hostKey) { return describe(tracker.release(hostKey)); }

    KeyTracker tracker;
};

}  // namespace

class TestC64InputCore : public QObject
{
    Q_OBJECT

private slots:

    // =========================================================================
    // KeyTracker
    // =========================================================================

    void testTracker_letter_pressesAndReleases()
    {
        Typist typist;
        QCOMPARE(typist.down(1, stroke("a")), QString("+a"));
        QVERIFY(!typist.tracker.isEmpty());
        QCOMPARE(typist.up(1), QString("-a"));
        QVERIFY(typist.tracker.isEmpty());
    }

    void testTracker_shiftedLetter_followsTheHostsShift()
    {
        Typist typist;
        QCOMPARE(typist.down(HostShift, stroke("left_shift")), QString("+left_shift"));
        QCOMPARE(typist.down(1, stroke("a")), QString("+a"));
        QCOMPARE(typist.up(HostShift), QString("-left_shift"));
        QCOMPARE(typist.up(1), QString("-a"));
    }

    void testTracker_modifiersHeldWithAKey_reachTheC64AtOnce()
    {
        // A game may steer with a letter and fire with Shift
        Typist typist;
        typist.down(1, stroke("a"));
        QCOMPARE(typist.down(HostShift, stroke("left_shift")), QString("+left_shift"));
        QCOMPARE(typist.down(HostAlt, stroke("commodore")), QString("+commodore"));
        QCOMPARE(typist.up(HostShift), QString("-left_shift"));
    }

    void testTracker_at_liftsShiftWhileHeld()
    {
        // Shift+2 on a US keyboard
        Typist typist;
        typist.down(HostShift, stroke("left_shift"));
        QCOMPARE(typist.down(1, stroke("at", false)), QString("-left_shift +at"));
        QCOMPARE(typist.up(1), QString("-at +left_shift"));
        QCOMPARE(typist.up(HostShift), QString("-left_shift"));
    }

    void testTracker_at_shiftReleasedFirst()
    {
        Typist typist;
        typist.down(HostShift, stroke("left_shift"));
        typist.down(1, stroke("at", false));
        QCOMPARE(typist.up(HostShift), QString());
        QCOMPARE(typist.up(1), QString("-at"));
        QVERIFY(typist.tracker.isEmpty());
    }

    void testTracker_quote_keepsShiftThoughTheHostLetsGoOfIt()
    {
        // Shift+' on a US keyboard
        Typist typist;
        typist.down(HostShift, stroke("left_shift"));
        QCOMPARE(typist.down(1, stroke("2", true)), QString("+2"));
        QCOMPARE(typist.up(HostShift), QString());
        QCOMPARE(typist.up(1), QString("-2 -left_shift"));
        QVERIFY(typist.tracker.isEmpty());
    }

    void testTracker_apostrophe_addsShiftWhileHeld()
    {
        Typist typist;
        QCOMPARE(typist.down(1, stroke("7", true)), QString("+left_shift +7"));
        QCOMPARE(typist.up(1), QString("-7 -left_shift"));
    }

    void testTracker_rollover_theLatestKeyDecidesShift()
    {
        Typist typist;
        typist.down(1, stroke("2", true));
        QCOMPARE(typist.down(2, stroke("a")), QString("-left_shift +a"));
        QCOMPARE(typist.up(1), QString("-2"));
        QCOMPARE(typist.up(2), QString("-a"));
        QVERIFY(typist.tracker.isEmpty());
    }

    void testTracker_sameC64KeyTwice_goesToTheLatestHostKey()
    {
        // ' and 7 are one key on the C64
        Typist typist;
        typist.down(1, stroke("7", true));
        QCOMPARE(typist.down(2, stroke("7", false)), QString("-7 -left_shift +7"));
        QCOMPARE(typist.up(1), QString());
        QCOMPARE(typist.up(2), QString("-7"));
        QVERIFY(typist.tracker.isEmpty());
    }

    void testTracker_bothShiftKeys_shiftLastsUntilBothAreUp()
    {
        Typist typist;
        QCOMPARE(typist.down(HostShift, stroke("left_shift")), QString("+left_shift"));
        QCOMPARE(typist.down(HostRightShift, stroke("left_shift")), QString());
        QCOMPARE(typist.up(HostShift), QString());
        QCOMPARE(typist.up(HostRightShift), QString("-left_shift"));
    }

    void testTracker_altGrCharacter_liftsControlAndCommodore()
    {
        Typist typist;
        typist.down(HostControl, stroke("ctrl"));
        typist.down(HostAlt, stroke("commodore"));
        KeyStroke at = stroke("at", false);
        at.liftsCtrlAndCommodore = true;

        QCOMPARE(typist.down(1, at), QString("-ctrl -commodore +at"));
        QCOMPARE(typist.up(1), QString("-at +ctrl +commodore"));
    }

    void testTracker_restore_isTappedAndNotHeld()
    {
        Typist typist;
        QCOMPARE(typist.down(1, stroke("run_stop")), QString("+run_stop"));
        QCOMPARE(typist.down(2, stroke("restore")), QString("!restore"));
        QCOMPARE(typist.up(2), QString());
        QCOMPARE(typist.up(1), QString("-run_stop"));
    }

    void testTracker_keyDownTwice_isReleasedInBetween()
    {
        Typist typist;
        typist.down(1, stroke("a"));
        QCOMPARE(typist.down(1, stroke("a")), QString("-a +a"));
    }

    void testTracker_unknownKeyUp_isIgnored()
    {
        Typist typist;
        QCOMPARE(typist.up(1), QString());
    }

    void testTracker_shiftPressedElsewhere_countsForTheLetter()
    {
        Typist typist;
        QCOMPARE(typist.down(1, stroke("a"), true), QString("+left_shift +a"));
        QCOMPARE(typist.up(1), QString("-a -left_shift"));
    }

    void testTracker_releaseAll_letsGoOfKeysThenModifiers()
    {
        Typist typist;
        typist.down(HostShift, stroke("left_shift"));
        typist.down(1, stroke("a"));
        typist.down(2, stroke("b"));

        QCOMPARE(describe(typist.tracker.releaseAll()), QString("-a -b -left_shift"));

        QVERIFY(typist.tracker.isEmpty());
        QCOMPARE(typist.up(1), QString());
        QCOMPARE(describe(typist.tracker.releaseAll()), QString());
    }

    void testTracker_clear_forgetsWithoutReleasing()
    {
        Typist typist;
        typist.down(HostShift, stroke("left_shift"));
        typist.down(1, stroke("a"));
        typist.tracker.clear();
        QVERIFY(typist.tracker.isEmpty());
        QCOMPARE(typist.up(1), QString());
    }

    // =========================================================================
    // takeNextBatch
    // =========================================================================

    void testBatches_data()
    {
        QTest::addColumn<QString>("events");
        QTest::addColumn<QStringList>("batches");

        QTest::newRow("nothing") << QString() << QStringList();
        QTest::newRow("one key") << "+a -a" << QStringList{"+a", "-a"};
        QTest::newRow("modifier goes before its key")
            << "+left_shift +2 -2 -left_shift"
            << QStringList{"+left_shift", "+2", "-2 -left_shift"};
        QTest::newRow("one key down at a time") << "+a +b" << QStringList{"+a", "+b"};
        QTest::newRow("rollover") << "+a +b -a +c -b -c"
                                  << QStringList{"+a", "+b -a", "+c -b", "-c"};
        QTest::newRow("typing") << "+a -a +b -b" << QStringList{"+a", "-a +b", "-b"};
        QTest::newRow("double letter") << "+l -l +l -l" << QStringList{"+l", "-l", "+l", "-l"};
        QTest::newRow("later shift waits for the key before it")
            << "+b +left_shift +2" << QStringList{"+b", "+left_shift", "+2"};
        QTest::newRow("shift lasts as long as its key is new")
            << "+left_shift +a -left_shift -a"
            << QStringList{"+left_shift", "+a", "-left_shift -a"};
        QTest::newRow("shift from an earlier batch is not let go with the key either")
            << "+a -left_shift -a" << QStringList{"+a", "-left_shift -a"};
        QTest::newRow("shift lifted for a key")
            << "+left_shift -left_shift +at -at +left_shift -left_shift"
            << QStringList{"+left_shift", "-left_shift", "+at", "-at +left_shift", "-left_shift"};
        QTest::newRow("modifiers alone")
            << "+commodore +left_shift -left_shift -commodore"
            << QStringList{"+commodore +left_shift", "-left_shift -commodore"};
        QTest::newRow("restore") << "+run_stop !restore -run_stop"
                                 << QStringList{"+run_stop", "!restore -run_stop"};
        QTest::newRow("release all stands alone")
            << "-a release_all +a" << QStringList{"-a", "release_all", "+a"};
        QTest::newRow("many releases") << "-a -b -left_shift" << QStringList{"-a -b -left_shift"};
    }

    void testBatches()
    {
        QFETCH(QString, events);
        QFETCH(QStringList, batches);

        QList<InputEvent> pending = parseEvents(events);
        QStringList taken;
        while (!pending.isEmpty()) {
            taken << describe(c64inputcore::takeNextBatch(pending));
        }
        QCOMPARE(taken, batches);
    }

    /// The KERNAL reports only one of the keys held. H hides E, so E must be seen once H is up.
    void testBatches_overlappingKeys_showTheHiddenKeyBeforeTheNext()
    {
        KeyTracker tracker;
        QList<InputEvent> pending = tracker.press(1, stroke("h"));
        QCOMPARE(describe(c64inputcore::takeNextBatch(pending)), QString("+h"));
        pending << tracker.press(2, stroke("e"));
        QCOMPARE(describe(c64inputcore::takeNextBatch(pending)), QString("+e"));

        pending << tracker.release(1) << tracker.press(3, stroke("l")) << tracker.release(2);
        QCOMPARE(describe(c64inputcore::takeNextBatch(pending)), QString("-h"));
        QCOMPARE(describe(c64inputcore::takeNextBatch(pending)), QString("+l -e"));
        QVERIFY(pending.isEmpty());
    }

    void testBatches_overlappingKeysFallingBehind_takeOneBatchPerKey()
    {
        KeyTracker tracker;
        QList<InputEvent> pending;
        pending << tracker.press(1, stroke("h")) << tracker.press(2, stroke("e"))
                << tracker.release(1) << tracker.press(3, stroke("l")) << tracker.release(2)
                << tracker.release(3);
        QStringList taken;
        while (!pending.isEmpty()) {
            taken << describe(c64inputcore::takeNextBatch(pending));
        }
        QCOMPARE(taken, QStringList({"+h", "+e -h", "+l -e", "-l"}));
    }

    void testBatches_stayWithinTheDevicesLimits()
    {
        QList<InputEvent> pending;
        for (int i = 0; i < 100; ++i) {
            pending << InputEvent{Kind::Release, QStringLiteral("cursor_left_right%1").arg(i)};
        }
        QList<InputEvent> batch = c64inputcore::takeNextBatch(pending);
        QCOMPARE(batch.size(), c64inputcore::MaxBatchSize);
        QCOMPARE(pending.size(), 100 - c64inputcore::MaxBatchSize);
        // The most that the joysticks can add: three parts in two ports, changing over
        for (int i = 0; i < 12; ++i) {
            batch << InputEvent{Kind::Release, QStringLiteral("right"), false, 2};
        }
        QVERIFY(QJsonDocument(c64inputcore::toRequestBody(batch))
                    .toJson(QJsonDocument::Compact)
                    .size() < 4096);
    }

    void testPressesKeys()
    {
        QVERIFY(c64inputcore::pressesKeys(parseEvents("-a +b")));
        QVERIFY(c64inputcore::pressesKeys(parseEvents("!restore")));
        QVERIFY(!c64inputcore::pressesKeys(parseEvents("-a release_all")));
        QVERIFY(!c64inputcore::pressesKeys({}));
    }

    void testReleasesAll()
    {
        QVERIFY(c64inputcore::releasesAll(parseEvents("release_all")));
        QVERIFY(!c64inputcore::releasesAll(parseEvents("-a +b")));
        QVERIFY(!c64inputcore::releasesAll({}));
    }

    void testToRequestBody_joystick()
    {
        const QList<InputEvent> events{{Kind::Release, "left", false, 1},
                                       {Kind::Press, "fire", false, 2}};
        const QByteArray expected = R"({"events":[
            {"kind":"joystick","port":1,"inputs":["left"],"transition":"release"},
            {"kind":"joystick","port":2,"inputs":["fire"],"transition":"press"}]})";
        QCOMPARE(QJsonDocument(c64inputcore::toRequestBody(events)),
                 QJsonDocument::fromJson(expected));
        QVERIFY(c64inputcore::pressesKeys(events));
    }

    void testToRequestBody_everyKindOfEvent()
    {
        const QByteArray expected = R"({"events":[
            {"kind":"release_all"},
            {"kind":"keyboard","inputs":["left_shift"],"transition":"press"},
            {"kind":"keyboard","inputs":["a"],"transition":"release"},
            {"kind":"keyboard","inputs":["restore"],"transition":"tap"}]})";
        QCOMPARE(QJsonDocument(c64inputcore::toRequestBody(
                     parseEvents("release_all +left_shift -a !restore"))),
                 QJsonDocument::fromJson(expected));
    }
};

QTEST_MAIN(TestC64InputCore)
#include "test_c64inputcore.moc"
