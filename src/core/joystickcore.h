#ifndef JOYSTICKCORE_H
#define JOYSTICKCORE_H

#include "c64inputcore.h"

#include <QList>

#include <array>

/**
 * @brief Pure logic that turns host keys going down and up into moves of a C64 joystick.
 */
namespace joystickcore {

/// A control port of the C64. The value is the number printed next to it.
enum class Port { One = 1, Two = 2 };

/// The port that most games read.
inline constexpr Port DefaultPort = Port::Two;

/// Returns the port with that number, or the default one if there is none.
[[nodiscard]] Port portFromInt(int number);

/// What a key can do to the stick.
enum class Input { Up, Down, Left, Right, Fire };

/// The parts of a joystick that move independently. A stick cannot be left and right at once.
enum class Part { Vertical, Horizontal, Fire };

/**
 * @brief One part of the stick going to a new position.
 */
struct Move
{
    Part part = Part::Fire;
    int position = 0;  ///< -1 for up or left, 1 for down, right or fire, 0 for let go

    bool operator==(const Move &other) const
    {
        return part == other.part && position == other.position;
    }
};

/**
 * @brief Follows the host keys that are held down, and where they hold the stick.
 *
 * Of two opposite directions the one pressed last counts, until it is released.
 */
class KeyTracker
{
public:
    /**
     * @brief Records a host key going down.
     * @param hostKey Identifies the physical key; the same for its key-up.
     * @return How the stick moves, in order.
     */
    QList<Move> press(quint64 hostKey, Input input);

    /**
     * @brief Records a host key going up. Unknown keys are ignored.
     * @return How the stick moves, in order.
     */
    QList<Move> release(quint64 hostKey);

    /// Lets go of the stick, as if every host key went up.
    QList<Move> releaseAll();

    /// Forgets everything that is held.
    void clear() { held_.clear(); }

private:
    struct HeldKey
    {
        quint64 hostKey = 0;
        Input input = Input::Fire;
    };

    [[nodiscard]] int position(Part part) const;

    QList<HeldKey> held_;  ///< Oldest first
};

/**
 * @brief Moves waiting to go to the device, each as soon as it makes sense.
 *
 * Most games look at the stick once per video frame. So a part that has moved stays where
 * it is until it was noteSeen(), or a quick tap would go unnoticed. Until then, moves of other
 * parts may still go, as long as none overtakes another.
 *
 * When the device falls behind, every press of fire is kept, but a direction only has its
 * last two moves replayed: enough for one tap, without steering along an old course.
 */
class MoveQueue
{
public:
    void add(Port port, const QList<Move> &moves);

    /**
     * @brief Removes the moves that can go to the device now.
     * @return What to send in one request; empty if nothing can go yet.
     */
    [[nodiscard]] QList<c64inputcore::InputEvent> takeNext();

    /// Records that a request to the device lets go of everything it holds.
    void noteReleaseAll();

    /// Identifies the latest request that takeNext() or noteReleaseAll() was about.
    [[nodiscard]] quint64 latestRequest() const { return latestRequest_; }

    /// Records that a game has had the time to see what a request and those before it did.
    void noteSeen(quint64 request) { seenRequest_ = qMax(seenRequest_, request); }

    /// Returns whether there are requests that a game may not have seen the effect of.
    [[nodiscard]] bool hasUnseen() const { return seenRequest_ < latestRequest_; }

    /// Forgets all moves, as if nothing was held on the device.
    void clear();

    /// Returns whether no moves are waiting.
    [[nodiscard]] bool isEmpty() const { return steps_.isEmpty(); }

    /// Returns whether the moves sent so far leave anything held on the device.
    [[nodiscard]] bool holdsAnything() const;

private:
    struct Step
    {
        Port port = DefaultPort;
        Move move;
    };

    /// One part of the stick in one port, as the device has it.
    struct PartState
    {
        int position = 0;
        quint64 movedIn = 0;  ///< The request that moved it last
    };

    [[nodiscard]] PartState &stateOf(const Step &step);
    void dropOldCourse(const Step &latest);

    QList<Step> steps_;
    std::array<PartState, 6> states_{};
    quint64 latestRequest_ = 0;
    quint64 seenRequest_ = 0;
};

}  // namespace joystickcore

#endif  // JOYSTICKCORE_H
