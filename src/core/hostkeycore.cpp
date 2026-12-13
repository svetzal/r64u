#include "hostkeycore.h"

#include <QChar>

#include <algorithm>
#include <array>

namespace hostkeycore {

namespace {

using c64inputcore::KeyStroke;

/// How a C64 key relates to SHIFT.
enum class ShiftUse { AsOnHost, Up, Down };

struct NamedKey
{
    int hostKey;
    const char *c64Key;
    ShiftUse shift;
};

struct SymbolKey
{
    char16_t symbol;
    const char *c64Key;
    ShiftUse shift;
};

constexpr std::array NamedKeys{
    NamedKey{Qt::Key_Return, "return", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_Enter, "return", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_Space, "space", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_Backspace, "inst_del", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_Delete, "inst_del", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_Insert, "inst_del", ShiftUse::Down},
    NamedKey{Qt::Key_Home, "clr_home", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_Escape, "run_stop", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_PageUp, "restore", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_Up, "cursor_up_down", ShiftUse::Down},
    NamedKey{Qt::Key_Down, "cursor_up_down", ShiftUse::Up},
    NamedKey{Qt::Key_Left, "cursor_left_right", ShiftUse::Down},
    NamedKey{Qt::Key_Right, "cursor_left_right", ShiftUse::Up},
    NamedKey{Qt::Key_F1, "f1", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_F2, "f1", ShiftUse::Down},
    NamedKey{Qt::Key_F3, "f3", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_F4, "f3", ShiftUse::Down},
    NamedKey{Qt::Key_F5, "f5", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_F6, "f5", ShiftUse::Down},
    NamedKey{Qt::Key_F7, "f7", ShiftUse::AsOnHost},
    NamedKey{Qt::Key_F8, "f7", ShiftUse::Down},
};

constexpr std::array SymbolKeys{
    SymbolKey{u'!', "1", ShiftUse::Down},       SymbolKey{u'"', "2", ShiftUse::Down},
    SymbolKey{u'#', "3", ShiftUse::Down},       SymbolKey{u'$', "4", ShiftUse::Down},
    SymbolKey{u'%', "5", ShiftUse::Down},       SymbolKey{u'&', "6", ShiftUse::Down},
    SymbolKey{u'\'', "7", ShiftUse::Down},      SymbolKey{u'(', "8", ShiftUse::Down},
    SymbolKey{u')', "9", ShiftUse::Down},       SymbolKey{u'*', "star", ShiftUse::Up},
    SymbolKey{u'+', "plus", ShiftUse::Up},      SymbolKey{u',', "comma", ShiftUse::Up},
    SymbolKey{u'-', "minus", ShiftUse::Up},     SymbolKey{u'.', "period", ShiftUse::Up},
    SymbolKey{u'/', "slash", ShiftUse::Up},     SymbolKey{u':', "colon", ShiftUse::Up},
    SymbolKey{u';', "semicolon", ShiftUse::Up}, SymbolKey{u'<', "comma", ShiftUse::Down},
    SymbolKey{u'=', "equals", ShiftUse::Up},    SymbolKey{u'>', "period", ShiftUse::Down},
    SymbolKey{u'?', "slash", ShiftUse::Down},   SymbolKey{u'@', "at", ShiftUse::Up},
    SymbolKey{u'[', "colon", ShiftUse::Down},   SymbolKey{u'\\', "pound", ShiftUse::Up},
    SymbolKey{u'£', "pound", ShiftUse::Up},     SymbolKey{u']', "semicolon", ShiftUse::Down},
    SymbolKey{u'^', "arrow_up", ShiftUse::Up},  SymbolKey{u'_', "arrow_left", ShiftUse::Up},
};

KeyStroke makeStroke(const QString &key, ShiftUse shift)
{
    KeyStroke stroke;
    stroke.key = key;
    if (shift != ShiftUse::AsOnHost) {
        stroke.shift = shift == ShiftUse::Down;
    }
    return stroke;
}

bool isAsciiLetter(QChar character)
{
    const char16_t code = character.toLower().unicode();
    return code >= u'a' && code <= u'z';
}

bool isAsciiDigit(QChar character)
{
    return character >= QLatin1Char('0') && character <= QLatin1Char('9');
}

std::optional<KeyStroke> strokeForCharacter(QChar character)
{
    if (isAsciiLetter(character)) {
        return makeStroke(character.toLower(), ShiftUse::AsOnHost);
    }
    if (isAsciiDigit(character)) {
        return makeStroke(character, ShiftUse::Up);
    }
    const auto symbol =
        std::find_if(SymbolKeys.cbegin(), SymbolKeys.cend(), [character](const SymbolKey &entry) {
            return entry.symbol == character.unicode();
        });
    if (symbol == SymbolKeys.cend()) {
        return std::nullopt;
    }
    return makeStroke(QLatin1String(symbol->c64Key), symbol->shift);
}

std::optional<KeyStroke> strokeForModifier(const HostKey &hostKey, Platform platform)
{
    // X11 calls Alt "Meta" while Shift is down. These are its names for the two Alt keys.
    constexpr quint32 X11MetaLeft = 0xffe7;
    constexpr quint32 X11MetaRight = 0xffe8;

    const bool isMac = platform == Platform::MacOs;
    switch (hostKey.key) {
    case Qt::Key_Shift:
        return makeStroke(QStringLiteral("left_shift"), ShiftUse::AsOnHost);
    case Qt::Key_Alt:
        return makeStroke(QStringLiteral("commodore"), ShiftUse::AsOnHost);
    case Qt::Key_Control:
        if (!isMac) {
            return makeStroke(QStringLiteral("ctrl"), ShiftUse::AsOnHost);
        }
        break;
    case Qt::Key_Meta:
        if (isMac) {
            return makeStroke(QStringLiteral("ctrl"), ShiftUse::AsOnHost);
        }
        if (hostKey.nativeVirtualKey == X11MetaLeft || hostKey.nativeVirtualKey == X11MetaRight) {
            return makeStroke(QStringLiteral("commodore"), ShiftUse::AsOnHost);
        }
        break;
    default:
        break;
    }
    return std::nullopt;
}

std::optional<KeyStroke> strokeForTyping(const HostKey &hostKey, Platform platform)
{
    const bool isMac = platform == Platform::MacOs;
    const bool control = hostKey.modifiers.testFlag(isMac ? Qt::MetaModifier : Qt::ControlModifier);
    const bool alt = hostKey.modifiers.testFlag(Qt::AltModifier);

    const bool hasLatinKey = hostKey.key > 0 && hostKey.key <= 0xff;
    const QChar keyCharacter = hasLatinKey ? QChar(hostKey.key).toLower() : QChar();
    const QChar typed = hostKey.text.isEmpty() ? keyCharacter : hostKey.text.front();
    if (!control && !alt) {
        return strokeForCharacter(typed);
    }

    // On many layouts Alt or AltGr is how to type @, [ or \. On Windows, AltGr shows up
    // as Control and Alt together.
    const bool isAsciiSymbol = typed.unicode() > u' ' && typed.unicode() < 0x7f &&
                               !isAsciiLetter(typed) && !isAsciiDigit(typed);
    const bool typedWithAltGr = control && alt && !isMac;
    const bool typedWithAlt = alt && !control && typed != keyCharacter;
    if (isAsciiSymbol && (typedWithAltGr || typedWithAlt)) {
        std::optional<KeyStroke> stroke = strokeForCharacter(typed);
        if (stroke) {
            stroke->liftsCtrlAndCommodore = true;
        }
        return stroke;
    }

    // With Control the text is a control code, and with Option on a Mac a special
    // character (a ring on the a), so only the key itself says which letter or digit it is
    return strokeForCharacter(keyCharacter);
}

/// Returns whether the key is part of a combination with Command, or the Windows key.
bool belongsToHost(const HostKey &hostKey, Platform platform)
{
    const bool isMac = platform == Platform::MacOs;
    const bool commandHeld =
        hostKey.modifiers.testFlag(isMac ? Qt::ControlModifier : Qt::MetaModifier);
    // QKeyEvent counts a modifier key as held while it goes down, and X11 may call Alt "Meta"
    const bool isMaybeAlt = !isMac && hostKey.key == Qt::Key_Meta;
    return commandHeld && !isMaybeAlt;
}

}  // namespace

quint64 identify(const HostKey &hostKey)
{
    constexpr quint64 ByScanCode = quint64{1} << 32;
    constexpr quint64 ByVirtualKey = quint64{2} << 32;
    constexpr quint64 ByKey = quint64{3} << 32;

    // macOS gives no scan codes, and older versions of Qt say 1 for all its keys
    if (hostKey.nativeScanCode > 1) {
        return ByScanCode | hostKey.nativeScanCode;
    }
    // With both Shift keys down, macOS reports one going down and the other going up
    const bool isModifier = hostKey.key == Qt::Key_Shift || hostKey.key == Qt::Key_Control ||
                            hostKey.key == Qt::Key_Meta || hostKey.key == Qt::Key_Alt;
    // Virtual key 0 is a letter on a Mac, for which key() is reliable
    if (hostKey.nativeVirtualKey != 0 && !isModifier) {
        return ByVirtualKey | hostKey.nativeVirtualKey;
    }
    return ByKey | static_cast<quint32>(hostKey.key);
}

std::optional<KeyStroke> toC64(const HostKey &hostKey, Platform platform)
{
    if (belongsToHost(hostKey, platform)) {
        return std::nullopt;
    }
    if (const auto modifier = strokeForModifier(hostKey, platform)) {
        return modifier;
    }
    const auto named =
        std::find_if(NamedKeys.cbegin(), NamedKeys.cend(),
                     [&hostKey](const NamedKey &entry) { return entry.hostKey == hostKey.key; });
    if (named != NamedKeys.cend()) {
        return makeStroke(QLatin1String(named->c64Key), named->shift);
    }
    return strokeForTyping(hostKey, platform);
}

std::optional<joystickcore::Input> toJoystick(const HostKey &hostKey, Platform platform)
{
    using joystickcore::Input;

    if (belongsToHost(hostKey, platform)) {
        return std::nullopt;
    }
    switch (hostKey.key) {
    case Qt::Key_Up:
        return Input::Up;
    case Qt::Key_Down:
        return Input::Down;
    case Qt::Key_Left:
        return Input::Left;
    case Qt::Key_Right:
        return Input::Right;
    case Qt::Key_Space:
        return Input::Fire;
    default:
        return std::nullopt;
    }
}

}  // namespace hostkeycore
