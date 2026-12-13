#ifndef DEVICEDISCOVERYSERVICE_H
#define DEVICEDISCOVERYSERVICE_H

#include "idevicediscoveryservice.h"
#include "inetworkinterfaceprovider.h"

#include <QByteArray>
#include <QHostAddress>
#include <QTimer>
#include <QUdpSocket>

#include <chrono>
#include <memory>
#include <optional>

class QHostInfo;

/**
 * @brief Finds devices by asking the network with UDP datagrams (the Ultimate's ident service).
 *
 * Each search has its own random token, so late or stray replies are not mistaken for
 * answers. The request is repeated during the search, because datagrams get lost.
 */
class DeviceDiscoveryService : public IDeviceDiscoveryService
{
    Q_OBJECT

public:
    struct Options
    {
        quint16 port = devicediscoverycore::IdentPort;  ///< Port the requests go to

        /// Where to broadcast to; unset means every network this computer is attached to.
        std::optional<QList<QHostAddress>> broadcastTargets = std::nullopt;

        std::chrono::milliseconds repeatInterval{750};
        std::chrono::milliseconds duration{3000};
    };

    /**
     * @brief Constructs the service; nothing is sent until start().
     * @param networkProvider Tells which networks this computer is attached to.
     * @param options Where and how long to search.
     * @param parent Optional Qt parent.
     */
    DeviceDiscoveryService(std::unique_ptr<INetworkInterfaceProvider> networkProvider,
                           Options options, QObject *parent = nullptr);

    /// Constructs the service for this computer's real networks.
    explicit DeviceDiscoveryService(QObject *parent = nullptr);

    ~DeviceDiscoveryService() override;

    void start(const QStringList &hosts) override;
    void stop() override;
    [[nodiscard]] bool isSearching() const override { return searching_; }
    [[nodiscard]] QList<devicediscoverycore::DiscoveredDevice> devices() const override
    {
        return devices_;
    }
    [[nodiscard]] QStringList hostAddresses() const override;
    [[nodiscard]] bool isLookingUpHosts() const override { return !pendingLookups_.isEmpty(); }

private:
    void addHost(const QString &host);
    void onHostLookedUp(const QHostInfo &info);
    void sendToAll();
    void sendTo(const QHostAddress &target);
    void readReplies();
    void acceptReply(const QByteArray &datagram, const QHostAddress &sender);
    void finish();

    [[nodiscard]] QList<QHostAddress> broadcastTargets() const;

    std::unique_ptr<INetworkInterfaceProvider> networkProvider_;
    Options options_;

    QUdpSocket *socket_ = nullptr;
    QTimer *repeatTimer_ = nullptr;
    QTimer *endTimer_ = nullptr;

    bool searching_ = false;
    bool anythingSent_ = false;
    QString sendError_;
    QByteArray token_;
    QList<QHostAddress> hostAddresses_;
    QList<int> pendingLookups_;
    QList<devicediscoverycore::DiscoveredDevice> devices_;
};

#endif  // DEVICEDISCOVERYSERVICE_H
