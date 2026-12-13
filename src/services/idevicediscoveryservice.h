#ifndef IDEVICEDISCOVERYSERVICE_H
#define IDEVICEDISCOVERYSERVICE_H

#include "ierroremitter.h"

#include "core/devicediscoverycore.h"

#include <QList>
#include <QStringList>

/**
 * @brief Gateway interface for finding Ultimate devices on the local network.
 *
 * A search takes a few seconds and never blocks. One runs at a time, and the
 * service is shared, so act on its signals only for a search you started.
 */
class IDeviceDiscoveryService : public IErrorEmitter
{
    Q_OBJECT

public:
    /// How a search ended.
    enum class Outcome {
        Completed,    ///< The network was asked; devices() holds whoever answered
        NothingSent,  ///< Not one request left this computer, so nobody can have answered
    };
    Q_ENUM(Outcome)

    explicit IDeviceDiscoveryService(QObject *parent = nullptr);
    ~IDeviceDiscoveryService() override = default;

    /**
     * @brief Starts a search, replacing one that is running and forgetting its devices.
     *
     * No signal is emitted before this returns.
     *
     * @param hosts Addresses or names to ask directly as well, which also works where
     *        broadcasts are blocked. Empty entries are ignored.
     */
    virtual void start(const QStringList &hosts) = 0;

    /**
     * @brief Ends the search at once, without finished(). devices() keeps its contents.
     */
    virtual void stop() = 0;

    [[nodiscard]] virtual bool isSearching() const = 0;

    /// The devices heard in the latest search. New ones are added at the end.
    [[nodiscard]] virtual QList<devicediscoverycore::DiscoveredDevice> devices() const = 0;

    /// The IPv4 addresses of the hosts given to start(), as far as they are known.
    [[nodiscard]] virtual QStringList hostAddresses() const = 0;

    /// True while a name given to start() is still being looked up.
    [[nodiscard]] virtual bool isLookingUpHosts() const = 0;

signals:
    /// devices() changed: a device answered for the first time, or again with something
    /// new, such as a second address.
    void devicesChanged();

    /// The search ran its course.
    void finished(IDeviceDiscoveryService::Outcome outcome);
};

#endif  // IDEVICEDISCOVERYSERVICE_H
