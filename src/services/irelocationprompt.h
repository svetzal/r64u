#ifndef IRELOCATIONPROMPT_H
#define IRELOCATIONPROMPT_H

#include <QString>

#include <functional>

/**
 * @brief Asks the user whether to connect to their device at its new address.
 *
 * Isolates DeviceRelocationCoordinator from message boxes.
 */
class IRelocationPrompt
{
public:
    virtual ~IRelocationPrompt() = default;

    /**
     * @brief Shows the question and returns at once.
     * @param deviceName The device's own name for itself; show it as plain text.
     * @param newAddress Where it was found.
     * @param onAnswer Called once with the user's answer, unless dismiss() comes first.
     */
    virtual void ask(const QString &deviceName, const QString &newAddress,
                     std::function<void(bool accepted)> onAnswer) = 0;

    /// Takes the question back without an answer. Does nothing if none is showing.
    virtual void dismiss() = 0;
};

#endif  // IRELOCATIONPROMPT_H
