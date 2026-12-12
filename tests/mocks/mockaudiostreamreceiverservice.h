/**
 * @file mockaudiostreamreceiverservice.h
 * @brief Mock audio stream receiver for testing StreamingService.
 */

#ifndef MOCKAUDIOSTREAMRECEIVERSERVICE_H
#define MOCKAUDIOSTREAMRECEIVERSERVICE_H

#include "services/iaudiostreamreceiverservice.h"

/**
 * @brief Mock implementation of IAudioStreamReceiverService for testing.
 *
 * Records bind/close calls. bindResult_ controls bind() result.
 */
class MockAudioStreamReceiverService : public IAudioStreamReceiverService
{
    Q_OBJECT

public:
    explicit MockAudioStreamReceiverService(QObject *parent = nullptr)
        : IAudioStreamReceiverService(parent)
    {
    }
    ~MockAudioStreamReceiverService() override = default;

    bool bind() override
    {
        bindCalled_++;
        return bindResult_;
    }

    void close() override { closeCalled_++; }

    [[nodiscard]] bool isActive() const override { return isActive_; }

    /// @name Mock control methods
    /// @{
    void mockSetBindResult(bool result) { bindResult_ = result; }
    void mockSetIsActive(bool active) { isActive_ = active; }

    [[nodiscard]] int mockBindCallCount() const { return bindCalled_; }
    [[nodiscard]] int mockCloseCallCount() const { return closeCalled_; }
    /// @}

private:
    bool bindResult_ = true;
    bool isActive_ = false;
    int bindCalled_ = 0;
    int closeCalled_ = 0;
};

#endif  // MOCKAUDIOSTREAMRECEIVERSERVICE_H
