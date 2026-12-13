#include "devicediscoveryservice.h"

#include "networkinterfaceprovider.h"

#include "utils/logging.h"

#include <QHostInfo>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QRandomGenerator>

#include <utility>

using devicediscoverycore::DiscoveredDevice;
using devicediscoverycore::MergeResult;

namespace {

/// Most datagrams handled in one go, so that a flood cannot hold up the user interface.
constexpr int MaxDatagramsPerRead = 100;

constexpr int TokenBase = 36;

QByteArray randomToken()
{
    return QByteArray::number(QRandomGenerator::system()->generate64(), TokenBase);
}

}  // namespace

DeviceDiscoveryService::DeviceDiscoveryService(
    std::unique_ptr<INetworkInterfaceProvider> networkProvider, Options options, QObject *parent)
    : IDeviceDiscoveryService(parent), networkProvider_(std::move(networkProvider)),
      options_(std::move(options)), socket_(new QUdpSocket(this)), repeatTimer_(new QTimer(this)),
      endTimer_(new QTimer(this))
{
    repeatTimer_->setObjectName(QStringLiteral("RepeatTimer"));
    repeatTimer_->setInterval(options_.repeatInterval);
    endTimer_->setObjectName(QStringLiteral("EndTimer"));
    endTimer_->setSingleShot(true);

    connect(repeatTimer_, &QTimer::timeout, this, &DeviceDiscoveryService::sendToAll);
    connect(endTimer_, &QTimer::timeout, this, &DeviceDiscoveryService::finish);
    connect(socket_, &QUdpSocket::readyRead, this, &DeviceDiscoveryService::readReplies);

    // Never the end of a search: one network may be unreachable while another is fine,
    // and Windows reports a host without the service as a reset connection.
    connect(socket_, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        qCDebug(LogDevice) << "Device search: socket error:" << socket_->errorString();
    });
}

DeviceDiscoveryService::DeviceDiscoveryService(QObject *parent)
    : DeviceDiscoveryService(std::make_unique<NetworkInterfaceProvider>(), Options{}, parent)
{
}

DeviceDiscoveryService::~DeviceDiscoveryService()
{
    // ~QObject deletes the socket when this part of the object is already gone
    disconnect(socket_, nullptr, this, nullptr);
}

void DeviceDiscoveryService::start(const QStringList &hosts)
{
    stop();

    searching_ = true;
    anythingSent_ = false;
    sendError_.clear();
    devices_.clear();
    hostAddresses_.clear();
    token_ = randomToken();

    repeatTimer_->start();
    endTimer_->start(options_.duration);

    if (!socket_->bind(QHostAddress::AnyIPv4, 0)) {
        sendError_ = socket_->errorString();
        qCWarning(LogDevice) << "Device search: cannot open a socket:" << sendError_;
        repeatTimer_->stop();
        endTimer_->start(std::chrono::milliseconds::zero());
        return;
    }

    for (const QString &host : hosts) {
        addHost(host.trimmed());
    }
    sendToAll();
}

void DeviceDiscoveryService::stop()
{
    searching_ = false;
    repeatTimer_->stop();
    endTimer_->stop();
    for (const int lookup : std::as_const(pendingLookups_)) {
        QHostInfo::abortHostLookup(lookup);
    }
    pendingLookups_.clear();
    if (socket_->state() != QAbstractSocket::UnconnectedState) {
        socket_->close();
    }
}

QStringList DeviceDiscoveryService::hostAddresses() const
{
    QStringList texts;
    for (const QHostAddress &address : hostAddresses_) {
        texts.append(address.toString());
    }
    return texts;
}

void DeviceDiscoveryService::addHost(const QString &host)
{
    if (host.isEmpty()) {
        return;
    }
    const QHostAddress address(host);
    if (address.isNull()) {
        pendingLookups_.append(
            QHostInfo::lookupHost(host, this, &DeviceDiscoveryService::onHostLookedUp));
    } else if (address.protocol() == QAbstractSocket::IPv4Protocol) {
        hostAddresses_.append(address);
    }
}

void DeviceDiscoveryService::onHostLookedUp(const QHostInfo &info)
{
    if (!pendingLookups_.removeOne(info.lookupId())) {
        return;  // a lookup of an earlier search
    }
    for (const QHostAddress &address : info.addresses()) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol &&
            !hostAddresses_.contains(address)) {
            hostAddresses_.append(address);
            sendTo(address);
        }
    }
}

void DeviceDiscoveryService::sendToAll()
{
    // Direct requests first: a device answers in the order it was asked, so one that
    // still has its old address is heard from there before anywhere else.
    for (const QHostAddress &address : std::as_const(hostAddresses_)) {
        sendTo(address);
    }
    for (const QHostAddress &address : broadcastTargets()) {
        sendTo(address);
    }
}

void DeviceDiscoveryService::sendTo(const QHostAddress &target)
{
    if (socket_->writeDatagram(devicediscoverycore::buildRequest(token_), target, options_.port) <
        0) {
        sendError_ = socket_->errorString();
        qCDebug(LogDevice) << "Device search: cannot send to" << target.toString() << sendError_;
        return;
    }
    anythingSent_ = true;
}

QList<QHostAddress> DeviceDiscoveryService::broadcastTargets() const
{
    if (options_.broadcastTargets) {
        return *options_.broadcastTargets;
    }

    QList<devicediscoverycore::LocalAddress> localAddresses;
    for (const QNetworkInterface &networkInterface : networkProvider_->allInterfaces()) {
        const QNetworkInterface::InterfaceFlags flags = networkInterface.flags();
        for (const QNetworkAddressEntry &entry : networkInterface.addressEntries()) {
            devicediscoverycore::LocalAddress local;
            local.broadcast = entry.broadcast();
            local.isActive = flags.testFlag(QNetworkInterface::IsUp) &&
                             flags.testFlag(QNetworkInterface::IsRunning);
            local.isLoopback = flags.testFlag(QNetworkInterface::IsLoopBack);
            local.canBroadcast = flags.testFlag(QNetworkInterface::CanBroadcast);
            localAddresses.append(local);
        }
    }
    return devicediscoverycore::broadcastTargets(localAddresses);
}

void DeviceDiscoveryService::readReplies()
{
    // A listener may stop or restart the search from within a signal
    for (int i = 0; i < MaxDatagramsPerRead && searching_ && socket_->hasPendingDatagrams(); ++i) {
        // Invalid for a Windows "connection reset", which is read like a datagram
        const QNetworkDatagram datagram =
            socket_->receiveDatagram(devicediscoverycore::MaxReplySize + 1);
        if (datagram.isValid()) {
            acceptReply(datagram.data(), datagram.senderAddress());
        }
    }
}

void DeviceDiscoveryService::acceptReply(const QByteArray &datagram, const QHostAddress &sender)
{
    const std::optional<DiscoveredDevice> device =
        devicediscoverycore::parseReply(datagram, sender, token_);
    if (!device) {
        qCDebug(LogDevice) << "Device search: ignored a datagram from" << sender.toString();
        return;
    }

    if (devicediscoverycore::merge(devices_, *device) != MergeResult::Unchanged) {
        qCDebug(LogDevice) << "Device search: heard" << device->product << "at"
                           << device->addresses;
        emit devicesChanged();
    }
}

void DeviceDiscoveryService::finish()
{
    stop();
    if (anythingSent_) {
        emit finished(Outcome::Completed);
        return;
    }

    // A warning goes to the log and the status bar. Whoever started the search tells
    // the user where they are looking, so there is no dialog on top of that.
    emit errorReported(ErrorCategory::Connection, ErrorSeverity::Warning,
                       tr("Could not search for devices"), sendError_);
    emit finished(Outcome::NothingSent);
}
