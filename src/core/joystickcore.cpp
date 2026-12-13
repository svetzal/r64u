#include "joystickcore.h"

#include <QString>

#include <algorithm>
#include <utility>

namespace joystickcore {

namespace {

using c64inputcore::InputEvent;

constexpr std::array AllParts{Part::Vertical, Part::Horizontal, Part::Fire};

Move moveFor(Input input)
{
    switch (input) {
    case Input::Up:
        return {Part::Vertical, -1};
    case Input::Down:
        return {Part::Vertical, 1};
    case Input::Left:
        return {Part::Horizontal, -1};
    case Input::Right:
        return {Part::Horizontal, 1};
    case Input::Fire:
        break;
    }
    return {Part::Fire, 1};
}

/// Returns the device's name for a part being in a position other than 0.
QString inputName(const Move &move)
{
    switch (move.part) {
    case Part::Vertical:
        return move.position < 0 ? QStringLiteral("up") : QStringLiteral("down");
    case Part::Horizontal:
        return move.position < 0 ? QStringLiteral("left") : QStringLiteral("right");
    case Part::Fire:
        break;
    }
    return QStringLiteral("fire");
}

}  // namespace

Port portFromInt(int number)
{
    return number == static_cast<int>(Port::One) ? Port::One : DefaultPort;
}

QList<Move> KeyTracker::press(quint64 hostKey, Input input)
{
    // A key that goes down twice went up unseen
    QList<Move> moves = release(hostKey);

    const Move move = moveFor(input);
    const bool isNews = position(move.part) != move.position;
    held_ << HeldKey{hostKey, input};
    if (isNews) {
        moves << move;
    }
    return moves;
}

QList<Move> KeyTracker::release(quint64 hostKey)
{
    const auto released = std::find_if(
        held_.cbegin(), held_.cend(), [&](const HeldKey &held) { return held.hostKey == hostKey; });
    if (released == held_.cend()) {
        return {};
    }
    const Part part = moveFor(released->input).part;
    const int before = position(part);
    held_.erase(released);
    const int after = position(part);
    if (after == before) {
        return {};
    }
    return {Move{part, after}};
}

QList<Move> KeyTracker::releaseAll()
{
    QList<Move> moves;
    for (const Part part : AllParts) {
        if (position(part) != 0) {
            moves << Move{part, 0};
        }
    }
    held_.clear();
    return moves;
}

int KeyTracker::position(Part part) const
{
    const auto latest = std::find_if(held_.crbegin(), held_.crend(), [part](const HeldKey &held) {
        return moveFor(held.input).part == part;
    });
    return latest == held_.crend() ? 0 : moveFor(latest->input).position;
}

void MoveQueue::add(Port port, const QList<Move> &moves)
{
    for (const Move &move : moves) {
        const Step step{port, move};
        steps_ << step;
        if (move.part != Part::Fire) {
            dropOldCourse(step);
        }
    }
}

void MoveQueue::dropOldCourse(const Step &latest)
{
    constexpr qsizetype MovesOfATap = 2;

    const auto isSamePart = [&latest](const Step &step) {
        return step.port == latest.port && step.move.part == latest.move.part;
    };
    if (std::count_if(steps_.cbegin(), steps_.cend(), isSamePart) <= MovesOfATap) {
        return;
    }
    steps_.erase(std::find_if(steps_.cbegin(), steps_.cend(), isSamePart));

    // Without the move that was dropped, the next one may lead to where the stick is already
    const auto next = std::find_if(steps_.cbegin(), steps_.cend(), isSamePart);
    if (next->move.position == stateOf(*next).position) {
        steps_.erase(next);
    }
}

QList<InputEvent> MoveQueue::takeNext()
{
    const quint64 request = latestRequest_ + 1;
    QList<InputEvent> events;
    while (!steps_.isEmpty()) {
        const Step step = steps_.constFirst();
        PartState &state = stateOf(step);
        if (state.movedIn > seenRequest_) {
            break;
        }
        const int port = static_cast<int>(step.port);
        if (state.position != 0) {
            events << InputEvent{InputEvent::Kind::Release,
                                 inputName({step.move.part, state.position}), false, port};
        }
        if (step.move.position != 0) {
            events << InputEvent{InputEvent::Kind::Press, inputName(step.move), false, port};
        }
        state = {step.move.position, request};
        steps_.removeFirst();
    }
    if (!events.isEmpty()) {
        latestRequest_ = request;
    }
    return events;
}

void MoveQueue::noteReleaseAll()
{
    ++latestRequest_;
    states_.fill(PartState{0, latestRequest_});
}

void MoveQueue::clear()
{
    steps_.clear();
    for (PartState &state : states_) {
        state.position = 0;
    }
}

bool MoveQueue::holdsAnything() const
{
    return std::any_of(states_.cbegin(), states_.cend(),
                       [](const PartState &state) { return state.position != 0; });
}

MoveQueue::PartState &MoveQueue::stateOf(const Step &step)
{
    const std::size_t firstOfPort = step.port == Port::One ? 0 : AllParts.size();
    return states_.at(firstOfPort + static_cast<std::size_t>(step.move.part));
}

}  // namespace joystickcore
