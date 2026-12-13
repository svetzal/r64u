/**
 * @file test_hostkeycore.cpp
 * @brief Unit tests for reading host key events as C64 keys.
 *
 * The key codes, texts and modifiers are those Qt 6.11 was seen to report on macOS,
 * and what it is documented to report elsewhere.
 */

#include "core/hostkeycore.h"

#include <QtTest>

namespace {

using hostkeycore::HostKey;
using hostkeycore::Platform;

/// Describes a stroke as e.g. "a", "2 shift", "at noshift" or "at noshift lifted".
QString describe(const HostKey &hostKey, Platform platform)
{
    const auto stroke = hostkeycore::toC64(hostKey, platform);
    if (!stroke) {
        return QStringLiteral("nothing");
    }
    QString text = stroke->key;
    if (stroke->shift) {
        text += *stroke->shift ? QStringLiteral(" shift") : QStringLiteral(" noshift");
    }
    if (stroke->liftsCtrlAndCommodore) {
        text += QStringLiteral(" lifted");
    }
    return text;
}

HostKey typed(QChar character)
{
    HostKey hostKey;
    hostKey.key = character.toUpper().unicode();
    hostKey.text = character;
    return hostKey;
}

/// The names the firmware accepts, from INPUT_API_KEYBOARD_MAP in its input_api.h
const QStringList &firmwareNames()
{
    static const QStringList names =
        QStringLiteral("inst_del return cursor_left_right f7 f1 f3 f5 cursor_up_down 3 w a 4 z s e "
                       "left_shift 5 r d 6 c f t x 7 y g 8 b h u v 9 i j 0 m k o n plus p l minus "
                       "period colon at comma pound star semicolon clr_home right_shift equals "
                       "arrow_up slash 1 arrow_left ctrl 2 space commodore q run_stop restore")
            .split(QLatin1Char(' '));
    return names;
}

}  // namespace

class TestHostKeyCore : public QObject
{
    Q_OBJECT

private slots:

    void testCharacters_data()
    {
        QTest::addColumn<QString>("character");
        QTest::addColumn<QString>("expected");
        const QList<QPair<QString, QString>> rows{
            {"a", "a"},
            {"z", "z"},
            {"A", "a"},
            {"0", "0 noshift"},
            {"9", "9 noshift"},
            {"!", "1 shift"},
            {"\"", "2 shift"},
            {"#", "3 shift"},
            {"$", "4 shift"},
            {"%", "5 shift"},
            {"&", "6 shift"},
            {"'", "7 shift"},
            {"(", "8 shift"},
            {")", "9 shift"},
            {"*", "star noshift"},
            {"+", "plus noshift"},
            {",", "comma noshift"},
            {"-", "minus noshift"},
            {".", "period noshift"},
            {"/", "slash noshift"},
            {":", "colon noshift"},
            {";", "semicolon noshift"},
            {"<", "comma shift"},
            {"=", "equals noshift"},
            {">", "period shift"},
            {"?", "slash shift"},
            {"@", "at noshift"},
            {"[", "colon shift"},
            {"\\", "pound noshift"},
            {QString(QChar(0xa3)), "pound noshift"},
            {"]", "semicolon shift"},
            {"^", "arrow_up noshift"},
            {"_", "arrow_left noshift"},
            {"~", "nothing"},
            {"{", "nothing"},
            {QString(QChar(0xe4)), "nothing"},
        };
        for (const auto &[character, expected] : rows) {
            QTest::newRow(
                qPrintable(QStringLiteral("U+%1").arg(int(character.front().unicode()), 0, 16)))
                << character << expected;
        }
    }

    void testCharacters()
    {
        QFETCH(QString, character);
        QFETCH(QString, expected);
        const HostKey hostKey = typed(character.front());
        QCOMPARE(describe(hostKey, Platform::MacOs), expected);
        QCOMPARE(describe(hostKey, Platform::Other), expected);
    }

    void testNamedKeys_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<QString>("expected");
        QTest::newRow("Return") << int(Qt::Key_Return) << "return";
        QTest::newRow("Enter") << int(Qt::Key_Enter) << "return";
        QTest::newRow("Space") << int(Qt::Key_Space) << "space";
        QTest::newRow("Backspace") << int(Qt::Key_Backspace) << "inst_del";
        QTest::newRow("Delete") << int(Qt::Key_Delete) << "inst_del";
        QTest::newRow("Insert") << int(Qt::Key_Insert) << "inst_del shift";
        QTest::newRow("Home") << int(Qt::Key_Home) << "clr_home";
        QTest::newRow("Escape") << int(Qt::Key_Escape) << "run_stop";
        QTest::newRow("Page Up") << int(Qt::Key_PageUp) << "restore";
        QTest::newRow("Up") << int(Qt::Key_Up) << "cursor_up_down shift";
        QTest::newRow("Down") << int(Qt::Key_Down) << "cursor_up_down noshift";
        QTest::newRow("Left") << int(Qt::Key_Left) << "cursor_left_right shift";
        QTest::newRow("Right") << int(Qt::Key_Right) << "cursor_left_right noshift";
        QTest::newRow("F1") << int(Qt::Key_F1) << "f1";
        QTest::newRow("F2") << int(Qt::Key_F2) << "f1 shift";
        QTest::newRow("F3") << int(Qt::Key_F3) << "f3";
        QTest::newRow("F4") << int(Qt::Key_F4) << "f3 shift";
        QTest::newRow("F5") << int(Qt::Key_F5) << "f5";
        QTest::newRow("F6") << int(Qt::Key_F6) << "f5 shift";
        QTest::newRow("F7") << int(Qt::Key_F7) << "f7";
        QTest::newRow("F8") << int(Qt::Key_F8) << "f7 shift";
        QTest::newRow("F9") << int(Qt::Key_F9) << "nothing";
        QTest::newRow("Tab") << int(Qt::Key_Tab) << "nothing";
        QTest::newRow("Caps Lock") << int(Qt::Key_CapsLock) << "nothing";
        QTest::newRow("AltGr") << int(Qt::Key_AltGr) << "nothing";
    }

    void testNamedKeys()
    {
        QFETCH(int, key);
        QFETCH(QString, expected);
        HostKey hostKey;
        hostKey.key = key;
        QCOMPARE(describe(hostKey, Platform::MacOs), expected);
        QCOMPARE(describe(hostKey, Platform::Other), expected);
    }

    void testEveryC64Key_isOneTheFirmwareKnows()
    {
        QStringList unknown;
        for (int key = 0; key <= 0xff; ++key) {
            if (const auto stroke = hostkeycore::toC64(typed(QChar(key)), Platform::Other)) {
                if (!firmwareNames().contains(stroke->key)) {
                    unknown << stroke->key;
                }
            }
        }
        for (int key = Qt::Key_Escape; key <= Qt::Key_F35; ++key) {
            for (const Platform platform : {Platform::MacOs, Platform::Other}) {
                HostKey hostKey;
                hostKey.key = key;
                const auto stroke = hostkeycore::toC64(hostKey, platform);
                if (stroke && !firmwareNames().contains(stroke->key)) {
                    unknown << stroke->key;
                }
            }
        }
        QCOMPARE(unknown, QStringList());
    }

    void testModifierKeys_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<int>("modifiers");  // including itself, as QKeyEvent reports them
        QTest::addColumn<QString>("onMac");
        QTest::addColumn<QString>("elsewhere");
        QTest::newRow("Shift") << int(Qt::Key_Shift) << int(Qt::ShiftModifier) << "left_shift"
                               << "left_shift";
        QTest::newRow("Alt") << int(Qt::Key_Alt) << int(Qt::AltModifier) << "commodore"
                             << "commodore";
        QTest::newRow("Key_Control is Command on a Mac")
            << int(Qt::Key_Control) << int(Qt::ControlModifier) << "nothing" << "ctrl";
        QTest::newRow("Key_Meta is Control on a Mac")
            << int(Qt::Key_Meta) << int(Qt::MetaModifier) << "ctrl" << "nothing";
    }

    void testModifierKeys()
    {
        QFETCH(int, key);
        QFETCH(int, modifiers);
        QFETCH(QString, onMac);
        QFETCH(QString, elsewhere);
        HostKey hostKey;
        hostKey.key = key;
        hostKey.modifiers = Qt::KeyboardModifiers::fromInt(modifiers);
        QCOMPARE(describe(hostKey, Platform::MacOs), onMac);
        QCOMPARE(describe(hostKey, Platform::Other), elsewhere);
    }

    void testAltPressedAfterShiftOnX11_isStillCommodore()
    {
        HostKey alt;
        alt.key = Qt::Key_Meta;
        alt.modifiers = Qt::ShiftModifier | Qt::MetaModifier;
        alt.nativeVirtualKey = 0xffe7;
        QCOMPARE(describe(alt, Platform::Other), QString("commodore"));
    }

    void testCommandCombinations_stayOnThisComputer()
    {
        HostKey copy = typed(QLatin1Char('c'));
        copy.modifiers = Qt::ControlModifier;
        QCOMPARE(describe(copy, Platform::MacOs), QString("nothing"));

        HostKey shift;
        shift.key = Qt::Key_Shift;
        shift.modifiers = Qt::ControlModifier | Qt::ShiftModifier;
        QCOMPARE(describe(shift, Platform::MacOs), QString("nothing"));

        HostKey windowsKey = typed(QLatin1Char('e'));
        windowsKey.modifiers = Qt::MetaModifier;
        QCOMPARE(describe(windowsKey, Platform::Other), QString("nothing"));
    }

    void testControlCombinations_goByTheKey()
    {
        HostKey stop = typed(QLatin1Char('c'));
        stop.text = QChar(3);
        stop.modifiers = Qt::MetaModifier;
        QCOMPARE(describe(stop, Platform::MacOs), QString("c"));
        stop.modifiers = Qt::ControlModifier;
        QCOMPARE(describe(stop, Platform::Other), QString("c"));

        HostKey white = typed(QLatin1Char('2'));
        white.modifiers = Qt::ControlModifier;
        QCOMPARE(describe(white, Platform::Other), QString("2 noshift"));
    }

    void testOptionCombinationsOnAMac_goByTheKey()
    {
        HostKey optionA = typed(QLatin1Char('a'));
        optionA.modifiers = Qt::AltModifier;
        optionA.text = QChar(0xe5);  // a with a ring
        QCOMPARE(describe(optionA, Platform::MacOs), QString("a"));

        HostKey deadE = typed(QLatin1Char('e'));
        deadE.modifiers = Qt::AltModifier;
        deadE.text.clear();
        QCOMPARE(describe(deadE, Platform::MacOs), QString("e"));

        HostKey option3 = typed(QLatin1Char('3'));
        option3.modifiers = Qt::AltModifier;
        option3.text = QChar(0xa3);  // pound sign, on a US keyboard
        QCOMPARE(describe(option3, Platform::MacOs), QString("3 noshift"));
    }

    void testSymbolsThatNeedAltGr_areTyped()
    {
        // Option+L on a German Mac
        HostKey optionL = typed(QLatin1Char('l'));
        optionL.modifiers = Qt::AltModifier;
        optionL.text = QStringLiteral("@");
        QCOMPARE(describe(optionL, Platform::MacOs), QString("at noshift lifted"));

        // AltGr+Q on German Windows
        HostKey altGrQ = typed(QLatin1Char('@'));
        altGrQ.modifiers = Qt::ControlModifier | Qt::AltModifier;
        QCOMPARE(describe(altGrQ, Platform::Other), QString("at noshift lifted"));

        // AltGr+Q on German Linux
        HostKey levelThree = typed(QLatin1Char('@'));
        levelThree.modifiers = Qt::GroupSwitchModifier;
        QCOMPARE(describe(levelThree, Platform::Other), QString("at noshift"));
    }

    void testAltWithASymbolKey_isCommodoreAndThatKey()
    {
        HostKey altMinus = typed(QLatin1Char('-'));
        altMinus.modifiers = Qt::AltModifier;
        QCOMPARE(describe(altMinus, Platform::Other), QString("minus noshift"));
    }

    void testIdentify_sameKeyWhetherShiftIsDownOrNot()
    {
        HostKey down = typed(QLatin1Char('@'));
        HostKey up = typed(QLatin1Char('2'));
        down.nativeVirtualKey = up.nativeVirtualKey = 19;  // as on a Mac, without scan codes
        QCOMPARE(hostkeycore::identify(down), hostkeycore::identify(up));

        down.nativeScanCode = up.nativeScanCode = 11;  // as on Linux, where the symbol differs too
        down.nativeVirtualKey = 0x40;
        up.nativeVirtualKey = 0x32;
        QCOMPARE(hostkeycore::identify(down), hostkeycore::identify(up));
    }

    void testToJoystick_cursorKeysAndSpaceOnly()
    {
        using joystickcore::Input;
        const auto input = [](int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            HostKey hostKey;
            hostKey.key = key;
            hostKey.modifiers = modifiers;
            return hostkeycore::toJoystick(hostKey, Platform::MacOs);
        };
        QCOMPARE(input(Qt::Key_Up, Qt::KeypadModifier), Input::Up);
        QCOMPARE(input(Qt::Key_Down), Input::Down);
        QCOMPARE(input(Qt::Key_Left), Input::Left);
        QCOMPARE(input(Qt::Key_Right, Qt::ShiftModifier), Input::Right);
        QCOMPARE(input(Qt::Key_Space), Input::Fire);
        QVERIFY(!input(Qt::Key_A));
        QVERIFY(!input(Qt::Key_Return));
        // With Command, the key is for this computer
        QVERIFY(!input(Qt::Key_Left, Qt::ControlModifier));
    }

    void testIdentify_bothShiftKeysOfAMacAreOne()
    {
        HostKey left;
        left.key = Qt::Key_Shift;
        left.nativeVirtualKey = 56;
        HostKey right = left;
        right.nativeVirtualKey = 60;
        QCOMPARE(hostkeycore::identify(left), hostkeycore::identify(right));
    }

    void testIdentify_tellsKeysApart()
    {
        HostKey a = typed(QLatin1Char('a'));  // virtual key 0 on a Mac
        HostKey s = typed(QLatin1Char('s'));
        s.nativeVirtualKey = 1;
        HostKey shift;
        shift.key = Qt::Key_Shift;
        shift.nativeVirtualKey = 56;
        QVERIFY(hostkeycore::identify(a) != hostkeycore::identify(s));
        QVERIFY(hostkeycore::identify(a) != hostkeycore::identify(shift));
    }
};

QTEST_MAIN(TestHostKeyCore)
#include "test_hostkeycore.moc"
