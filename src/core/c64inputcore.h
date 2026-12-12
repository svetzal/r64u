#ifndef C64INPUTCORE_H
#define C64INPUTCORE_H

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

/**
 * @brief Pure logic that turns host keys going down and up into keys of the C64's own keyboard.
 *
 * C64 keys go by the names the device's REST API gives them ("a", "left_shift", "inst_del").
 */
namespace c64inputcore {

/// Most events sent in one request. The device takes 64, but no more than 4095 bytes.
inline constexpr int MaxBatchSize = 32;

/**
 * @brief One change to the C64's keyboard.
 */
struct InputEvent
{
    enum class Kind {
        Press,      ///< Holds a key down until it is released
        Release,    ///< Lets a key go
        Tap,        ///< Strikes RESTORE, which is not part of the keyboard matrix
        ReleaseAll  ///< Lets every key go
    };

    Kind kind = Kind::ReleaseAll;
    QString key;  ///< Empty for ReleaseAll

    /// True if a key pressed later is still down. The KERNAL reports only one of the keys that
    /// are held, so it may notice that one no sooner than when this one is up.
    bool uncoversKey = false;

    bool operator==(const InputEvent &other) const
    {
        return kind == other.kind && key == other.key;
    }
};

/**
 * @brief The C64 key that a host key stands for.
 */
struct KeyStroke
{
    QString key;

    /// Whether the C64's SHIFT must be down or up for it; unset if it follows the host's Shift.
    std::optional<bool> shift;

    /// True if CTRL and C= must be up, because the host's modifiers only served to type it.
    bool liftsCtrlAndCommodore = false;
};

/**
 * @brief Follows the host keys that are held down, and what they hold down on the C64.
 *
 * Each key-up releases exactly what its key-down pressed, whatever happened to the
 * modifiers in between. The key pressed last decides the state of SHIFT, CTRL and C=
 * for as long as it is held.
 */
class KeyTracker
{
public:
    /**
     * @brief Records a host key going down.
     * @param hostKey Identifies the physical key; the same for its key-up.
     * @param stroke What it stands for.
     * @param hostShift Whether the host reports Shift as held. Counts only if its
     *        key-down was never seen, as when it happened in another window.
     * @return What to do on the C64, in order.
     */
    QList<InputEvent> press(quint64 hostKey, const KeyStroke &stroke, bool hostShift = false);

    /**
     * @brief Records a host key going up. Unknown keys are ignored.
     * @return What to do on the C64, in order.
     */
    QList<InputEvent> release(quint64 hostKey);

    /// Lets go of everything, as if every host key went up.
    QList<InputEvent> releaseAll();

    /// Forgets everything that is held, without releasing it.
    void clear();

    /// Returns whether nothing is held on the C64.
    [[nodiscard]] bool isEmpty() const { return held_.isEmpty() && modifiersDown_.isEmpty(); }

private:
    struct HeldKey
    {
        quint64 hostKey = 0;
        KeyStroke stroke;
    };

    [[nodiscard]] bool hostHolds(const QString &modifier) const;
    [[nodiscard]] bool isWanted(const QString &modifier) const;
    void adjustModifiers(QList<InputEvent> &events);

    QList<HeldKey> held_;  ///< Oldest first
    QStringList modifiersDown_;
};

/**
 * @brief Removes from @p pending the events that can go to the device together.
 *
 * The KERNAL and most games look at the keyboard once per video frame, so every state
 * they must notice has to last until the next batch: a batch presses one key at most; it
 * never both presses and releases a key; and nothing follows a release that uncovers
 * another key. The look itself takes time, and may see one half of a batch without the
 * other, so modifiers change in a batch before the key that they go with.
 */
[[nodiscard]] QList<InputEvent> takeNextBatch(QList<InputEvent> &pending);

/// Returns whether @p events change nothing but SHIFT, CTRL and C=.
[[nodiscard]] bool changesOnlyModifiers(const QList<InputEvent> &events);

/// Returns whether any of @p events puts a key down.
[[nodiscard]] bool pressesKeys(const QList<InputEvent> &events);

/// Returns the body of a `POST /v1/machine:input` request.
[[nodiscard]] QJsonObject toRequestBody(const QList<InputEvent> &events);

}  // namespace c64inputcore

#endif  // C64INPUTCORE_H
