/**
 * @file mockdevicediscoveryservice.h
 * @brief Mock device discovery for testing what is done with the devices found.
 */

#ifndef MOCKDEVICEDISCOVERYSERVICE_H
#define MOCKDEVICEDISCOVERYSERVICE_H

#include "services/idevicediscoveryservice.h"

/**
 * @brief Mock implementation of IDeviceDiscoveryService.
 *
 * Nothing is sent; the mock control methods stand in for the network.
 */
class MockDeviceDiscoveryService : public IDeviceDiscoveryService
{
    Q_OBJECT

public:
    explicit MockDeviceDiscoveryService(QObject *parent = nullptr) : IDeviceDiscoveryService(parent)
    {
    }

    void start(const QStringList &hosts) override
    {
        ++startCalls_;
        lastHosts_ = hosts;
        searching_ = true;
        devices_.clear();
    }
    void stop() override { searching_ = false; }
    [[nodiscard]] bool isSearching() const override { return searching_; }
    [[nodiscard]] QList<devicediscoverycore::DiscoveredDevice> devices() const override
    {
        return devices_;
    }
    [[nodiscard]] QStringList hostAddresses() const override { return hostAddresses_; }
    [[nodiscard]] bool isLookingUpHosts() const override { return lookingUpHosts_; }

    /// @name Mock Control Methods
    /// @{
    void mockAnswer(const devicediscoverycore::DiscoveredDevice &device)
    {
        devicediscoverycore::merge(devices_, device);
        emit devicesChanged();
    }
    void mockFinish(Outcome outcome = Outcome::Completed)
    {
        searching_ = false;
        emit finished(outcome);
    }
    void mockSetHostAddresses(const QStringList &addresses) { hostAddresses_ = addresses; }
    void mockSetLookingUpHosts(bool lookingUp) { lookingUpHosts_ = lookingUp; }

    [[nodiscard]] int mockStartCallCount() const { return startCalls_; }
    [[nodiscard]] QStringList mockLastHosts() const { return lastHosts_; }
    /// @}

private:
    int startCalls_ = 0;
    QStringList lastHosts_;
    bool searching_ = false;
    bool lookingUpHosts_ = false;
    QStringList hostAddresses_;
    QList<devicediscoverycore::DiscoveredDevice> devices_;
};

#endif  // MOCKDEVICEDISCOVERYSERVICE_H
