/**
 * @file mockrelocationprompt.h
 * @brief Mock relocation prompt that a test answers.
 */

#ifndef MOCKRELOCATIONPROMPT_H
#define MOCKRELOCATIONPROMPT_H

#include "services/irelocationprompt.h"

#include <utility>

/**
 * @brief Mock implementation of IRelocationPrompt that records the question.
 */
class MockRelocationPrompt : public IRelocationPrompt
{
public:
    void ask(const QString &deviceName, const QString &newAddress,
             std::function<void(bool accepted)> onAnswer) override
    {
        ++askCalls_;
        lastDeviceName_ = deviceName;
        lastNewAddress_ = newAddress;
        onAnswer_ = std::move(onAnswer);
    }
    void dismiss() override { onAnswer_ = nullptr; }

    [[nodiscard]] bool mockIsShowing() const { return static_cast<bool>(onAnswer_); }
    [[nodiscard]] int mockAskCallCount() const { return askCalls_; }
    [[nodiscard]] QString mockLastDeviceName() const { return lastDeviceName_; }
    [[nodiscard]] QString mockLastNewAddress() const { return lastNewAddress_; }

    /// Answers the question that is showing.
    void mockAnswer(bool accepted) { std::exchange(onAnswer_, nullptr)(accepted); }

private:
    int askCalls_ = 0;
    QString lastDeviceName_;
    QString lastNewAddress_;
    std::function<void(bool accepted)> onAnswer_;
};

#endif  // MOCKRELOCATIONPROMPT_H
