#include "c64inputcore.h"

#include <QJsonArray>

#include <algorithm>
#include <iterator>
#include <utility>

namespace c64inputcore {

namespace {

using Kind = InputEvent::Kind;

const QString &shiftKey()
{
    static const QString key = QStringLiteral("left_shift");
    return key;
}

const QStringList &modifierKeys()
{
    static const QStringList keys{shiftKey(), QStringLiteral("ctrl"), QStringLiteral("commodore")};
    return keys;
}

bool isModifier(const QString &key)
{
    return modifierKeys().contains(key);
}

}  // namespace

QList<InputEvent> KeyTracker::press(quint64 hostKey, const KeyStroke &stroke, bool hostShift)
{
    if (stroke.key == QLatin1String("restore")) {
        return {{Kind::Tap, stroke.key}};
    }

    // A key that goes down twice went up unseen
    QList<InputEvent> events = release(hostKey);

    HeldKey pressed{hostKey, stroke};
    if (!isModifier(stroke.key)) {
        // Another host key may hold the same C64 key, as ' and 7 do. It has to go up
        // before it can go down again, and from then on it belongs to the new one.
        const auto sameKey = std::find_if(held_.cbegin(), held_.cend(), [&](const HeldKey &held) {
            return held.stroke.key == stroke.key;
        });
        if (sameKey != held_.cend()) {
            events << InputEvent{Kind::Release, stroke.key};
            held_.erase(sameKey);
        }
        if (!stroke.shift && hostShift && !hostHolds(shiftKey())) {
            pressed.stroke.shift = true;
        }
    }
    held_ << pressed;

    adjustModifiers(events);
    if (!isModifier(stroke.key)) {
        events << InputEvent{Kind::Press, stroke.key};
    }
    return events;
}

QList<InputEvent> KeyTracker::release(quint64 hostKey)
{
    const auto released = std::find_if(
        held_.cbegin(), held_.cend(), [&](const HeldKey &held) { return held.hostKey == hostKey; });
    if (released == held_.cend()) {
        return {};
    }

    QList<InputEvent> events;
    if (!isModifier(released->stroke.key)) {
        const bool uncoversKey =
            std::any_of(std::next(released), held_.cend(),
                        [](const HeldKey &later) { return !isModifier(later.stroke.key); });
        events << InputEvent{Kind::Release, released->stroke.key, uncoversKey};
    }
    held_.erase(released);
    adjustModifiers(events);
    return events;
}

QList<InputEvent> KeyTracker::releaseAll()
{
    QList<InputEvent> events;
    for (const HeldKey &held : std::as_const(held_)) {
        if (!isModifier(held.stroke.key)) {
            events << InputEvent{Kind::Release, held.stroke.key};
        }
    }
    held_.clear();
    adjustModifiers(events);
    return events;
}

void KeyTracker::clear()
{
    held_.clear();
    modifiersDown_.clear();
}

bool KeyTracker::hostHolds(const QString &modifier) const
{
    return std::any_of(held_.cbegin(), held_.cend(),
                       [&](const HeldKey &held) { return held.stroke.key == modifier; });
}

bool KeyTracker::isWanted(const QString &modifier) const
{
    const auto newest = std::find_if(held_.crbegin(), held_.crend(), [](const HeldKey &held) {
        return !isModifier(held.stroke.key);
    });
    if (newest != held_.crend()) {
        if (modifier == shiftKey()) {
            if (newest->stroke.shift) {
                return *newest->stroke.shift;
            }
        } else if (newest->stroke.liftsCtrlAndCommodore) {
            return false;
        }
    }
    return hostHolds(modifier);
}

void KeyTracker::adjustModifiers(QList<InputEvent> &events)
{
    for (const QString &modifier : modifierKeys()) {
        const bool wanted = isWanted(modifier);
        if (wanted == modifiersDown_.contains(modifier)) {
            continue;
        }
        if (wanted) {
            modifiersDown_ << modifier;
        } else {
            modifiersDown_.removeOne(modifier);
        }
        events << InputEvent{wanted ? Kind::Press : Kind::Release, modifier};
    }
}

QList<InputEvent> takeNextBatch(QList<InputEvent> &pending)
{
    QList<InputEvent> batch;
    bool keyGoesDown = false;
    bool modifierChanges = false;

    const auto putsKeyDown = [](const InputEvent &event) {
        return event.kind == Kind::Tap || (event.kind == Kind::Press && !isModifier(event.key));
    };

    const auto fits = [&](const InputEvent &event) {
        if (batch.isEmpty()) {
            return true;
        }
        if (event.kind == Kind::ReleaseAll || batch.constLast().kind == Kind::ReleaseAll ||
            batch.constLast().uncoversKey) {
            return false;
        }
        const bool touched =
            std::any_of(batch.cbegin(), batch.cend(),
                        [&](const InputEvent &earlier) { return earlier.key == event.key; });
        // Once a key is down, only other keys may still go up
        const bool disturbsKey =
            keyGoesDown && (event.kind != Kind::Release || isModifier(event.key));
        const bool overtakesModifier = modifierChanges && putsKeyDown(event);
        return !touched && !disturbsKey && !overtakesModifier;
    };

    while (!pending.isEmpty() && batch.size() < MaxBatchSize && fits(pending.constFirst())) {
        const InputEvent event = pending.takeFirst();
        keyGoesDown = keyGoesDown || putsKeyDown(event);
        modifierChanges = modifierChanges || isModifier(event.key);
        batch << event;
    }
    return batch;
}

bool changesOnlyModifiers(const QList<InputEvent> &events)
{
    return std::all_of(events.cbegin(), events.cend(),
                       [](const InputEvent &event) { return isModifier(event.key); });
}

bool releasesAll(const QList<InputEvent> &events)
{
    return std::any_of(events.cbegin(), events.cend(),
                       [](const InputEvent &event) { return event.kind == Kind::ReleaseAll; });
}

bool pressesKeys(const QList<InputEvent> &events)
{
    return std::any_of(events.cbegin(), events.cend(), [](const InputEvent &event) {
        return event.kind == Kind::Press || event.kind == Kind::Tap;
    });
}

QJsonObject toRequestBody(const QList<InputEvent> &events)
{
    QJsonArray array;
    for (const InputEvent &event : events) {
        QString transition;
        switch (event.kind) {
        case Kind::Press:
            transition = QStringLiteral("press");
            break;
        case Kind::Release:
            transition = QStringLiteral("release");
            break;
        case Kind::Tap:
            transition = QStringLiteral("tap");
            break;
        case Kind::ReleaseAll:
            array << QJsonObject{{QStringLiteral("kind"), QStringLiteral("release_all")}};
            continue;
        }
        const bool isKey = event.joystickPort == 0;
        QJsonObject object{{QStringLiteral("kind"),
                            isKey ? QStringLiteral("keyboard") : QStringLiteral("joystick")},
                           {QStringLiteral("inputs"), QJsonArray{event.key}},
                           {QStringLiteral("transition"), transition}};
        if (!isKey) {
            object.insert(QStringLiteral("port"), event.joystickPort);
        }
        array << object;
    }
    return {{QStringLiteral("events"), array}};
}

}  // namespace c64inputcore
