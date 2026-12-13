#ifndef HOSTKEYCORE_H
#define HOSTKEYCORE_H

#include "c64inputcore.h"
#include "joystickcore.h"

#include <QString>
#include <Qt>

#include <optional>

/**
 * @brief Pure functions that read this computer's key events as keys of the C64.
 *
 * The mapping is symbolic: what the host key types decides, not where it sits, so
 * Shift+2 is the C64's @ key on a US keyboard and its SHIFT+2 (") on a British one.
 */
namespace hostkeycore {

/// Platforms differ in what Qt calls the physical Control key.
enum class Platform { MacOs, Other };

#ifdef Q_OS_MACOS
inline constexpr Platform ThisPlatform = Platform::MacOs;
#else
inline constexpr Platform ThisPlatform = Platform::Other;
#endif

/**
 * @brief What a QKeyEvent says about its key.
 */
struct HostKey
{
    int key = 0;
    QString text;
    Qt::KeyboardModifiers modifiers = Qt::NoModifier;
    quint32 nativeScanCode = 0;
    quint32 nativeVirtualKey = 0;
};

/**
 * @brief Identifies the physical key, alike for its key-down and its key-up.
 *
 * QKeyEvent::key() will not do: Shift+2 goes down as @, and goes up as 2 if Shift
 * went up first.
 */
[[nodiscard]] quint64 identify(const HostKey &hostKey);

/**
 * @brief Returns what a key means on the C64, or nothing if it is not for the C64.
 *
 * Combinations with Command (or the Windows key) belong to this computer.
 */
[[nodiscard]] std::optional<c64inputcore::KeyStroke> toC64(const HostKey &hostKey,
                                                           Platform platform = ThisPlatform);

/**
 * @brief Returns what a key does while the keyboard works a joystick, or nothing if it still types.
 *
 * The cursor keys are the directions and Space is fire.
 */
[[nodiscard]] std::optional<joystickcore::Input> toJoystick(const HostKey &hostKey,
                                                            Platform platform = ThisPlatform);

}  // namespace hostkeycore

#endif  // HOSTKEYCORE_H
