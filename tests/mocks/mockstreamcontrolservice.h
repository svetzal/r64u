/**
 * @file mockstreamcontrolservice.h
 * @brief Mock stream control service for testing StreamingService.
 */

#ifndef MOCKSTREAMCONTROLSERVICE_H
#define MOCKSTREAMCONTROLSERVICE_H

#include "services/istreamcontrolservice.h"

#include <QString>

/**
 * @brief Mock implementation of IStreamControlService for testing.
 *
 * Records all method calls for inspection. The device's answers are given
 * manually via mock control methods.
 */
class MockStreamControlService : public IStreamControlService
{
    Q_OBJECT

public:
    explicit MockStreamControlService(QObject *parent = nullptr) : IStreamControlService(parent) {}
    ~MockStreamControlService() override = default;

    void startAllStreams(const QString &targetHost, quint16 videoPort, quint16 audioPort) override
    {
        startAllStreamsCalled_++;
        lastTargetHost_ = targetHost;
        lastVideoPort_ = videoPort;
        lastAudioPort_ = audioPort;
    }

    void stopAllStreams() override
    {
        stopAllStreamsCalled_++;
        if (holdStops_) {
            idle_ = false;
        }
    }

    [[nodiscard]] bool isIdle() const override { return idle_; }

    /// @name Mock control methods
    /// @{

    void mockEmitStarted() { emit started(); }
    void mockEmitStartFailed(const QString &error) { emit startFailed(error); }

    /// Makes stops stay unanswered (not idle) until mockSettle().
    void mockHoldStops() { holdStops_ = true; }

    /// Answers every held stop and reports idle.
    void mockSettle()
    {
        idle_ = true;
        emit idle();
    }

    [[nodiscard]] int mockStartAllStreamsCallCount() const { return startAllStreamsCalled_; }
    [[nodiscard]] int mockStopAllStreamsCallCount() const { return stopAllStreamsCalled_; }
    [[nodiscard]] QString mockLastTargetHost() const { return lastTargetHost_; }
    [[nodiscard]] quint16 mockLastVideoPort() const { return lastVideoPort_; }
    [[nodiscard]] quint16 mockLastAudioPort() const { return lastAudioPort_; }
    /// @}

private:
    QString lastTargetHost_;
    quint16 lastVideoPort_ = 0;
    quint16 lastAudioPort_ = 0;
    int startAllStreamsCalled_ = 0;
    int stopAllStreamsCalled_ = 0;
    bool holdStops_ = false;
    bool idle_ = true;
};

#endif  // MOCKSTREAMCONTROLSERVICE_H
