#include "devicerelocationcoordinator.h"

#include "irelocationprompt.h"

#include "utils/logging.h"

#include <utility>

using ConnectionState = DeviceConnectionManager::ConnectionState;

DeviceRelocationCoordinator::DeviceRelocationCoordinator(DeviceConnectionManager *connection,
                                                         IDeviceDiscoveryService *discovery,
                                                         SavedDeviceService *savedDevice,
                                                         IRelocationPrompt *prompt, QObject *parent)
    : IErrorEmitter(parent), connection_(connection), discovery_(discovery),
      savedDevice_(savedDevice), prompt_(prompt), slowAttemptTimer_(new QTimer(this))
{
    slowAttemptTimer_->setObjectName(QStringLiteral("SlowAttemptTimer"));
    slowAttemptTimer_->setSingleShot(true);
    slowAttemptTimer_->setInterval(SlowAttemptDelay);
    connect(slowAttemptTimer_, &QTimer::timeout, this, &DeviceRelocationCoordinator::onSlowAttempt);

    connect(connection_, &DeviceConnectionManager::stateChanged, this,
            &DeviceRelocationCoordinator::onStateChanged);
    connect(connection_, &DeviceConnectionManager::connected, this,
            &DeviceRelocationCoordinator::onConnected);
    // Only when the user cancels or disconnects; a failure reports an error instead
    connect(connection_, &DeviceConnectionManager::disconnected, this,
            &DeviceRelocationCoordinator::onCancelled);
    connect(connection_, &IErrorEmitter::errorReported, this,
            &DeviceRelocationCoordinator::onConnectionError);

    connect(discovery_, &IDeviceDiscoveryService::devicesChanged, this,
            &DeviceRelocationCoordinator::onDevicesChanged);
    connect(discovery_, &IDeviceDiscoveryService::finished, this,
            &DeviceRelocationCoordinator::onSearchFinished);
}

void DeviceRelocationCoordinator::setEnabled(bool enabled)
{
    enabled_ = enabled;
    if (enabled) {
        return;
    }
    const std::optional<HeldError> error = std::exchange(heldError_, std::nullopt);
    abandon();
    heldError_ = error;
    releaseHeldErrorQuietly();
}

void DeviceRelocationCoordinator::onStateChanged(ConnectionState state)
{
    switch (state) {
    case ConnectionState::Connecting:
        abandon();
        searchedThisAttempt_ = false;
        attemptHost_ = connection_->host();
        slowAttemptTimer_->start();
        break;
    case ConnectionState::Reconnecting:
        // Its own attempts are short and repeated; the search waits until they are given up
        abandon();
        searchedThisAttempt_ = false;
        attemptHost_ = connection_->host();
        break;
    case ConnectionState::Connected:
        abandon();
        break;
    case ConnectionState::Disconnected:
        slowAttemptTimer_->stop();
        break;
    }
}

void DeviceRelocationCoordinator::onConnected()
{
    const DeviceInfo info = connection_->deviceInfo();
    savedDevice_->rememberIdentity(connection_->host(), {info.uniqueId, info.hostname});
}

void DeviceRelocationCoordinator::onCancelled()
{
    abandon();
    searchedThisAttempt_ = true;  // and not for a late error of this attempt either
}

void DeviceRelocationCoordinator::onSlowAttempt()
{
    if (connection_->state() == ConnectionState::Connecting && !connection_->isRestConnected()) {
        startSearch();
    }
}

void DeviceRelocationCoordinator::onConnectionError(ErrorCategory category, ErrorSeverity severity,
                                                    const QString &title, const QString &details)
{
    const bool attemptFailed = severity == ErrorSeverity::Critical &&
                               connection_->state() == ConnectionState::Disconnected;
    if (attemptFailed && (phase_ != Phase::Idle || startSearch())) {
        qCWarning(LogDevice).noquote()
            << "Looking for the device before reporting:" << title << details;
        heldError_ = HeldError{category, severity, title, details};
        return;
    }
    emit errorReported(category, severity, title, details);
}

void DeviceRelocationCoordinator::onDevicesChanged()
{
    if (phase_ == Phase::Searching) {
        considerOffer(false);
    }
}

void DeviceRelocationCoordinator::onSearchFinished()
{
    if (phase_ == Phase::Searching) {
        considerOffer(true);
    }
}

bool DeviceRelocationCoordinator::startSearch()
{
    if (!enabled_ || searchedThisAttempt_ || attemptHost_ != savedDevice_->host()) {
        return false;
    }
    sought_ = savedDevice_->identityAt(attemptHost_);
    if (sought_.uniqueId.isEmpty()) {
        return false;
    }

    slowAttemptTimer_->stop();
    searchedThisAttempt_ = true;
    phase_ = Phase::Searching;
    discovery_->start({attemptHost_});
    emit lookingForDevice(sought_.hostname.isEmpty() ? attemptHost_ : sought_.hostname);
    return true;
}

void DeviceRelocationCoordinator::considerOffer(bool searchIsOver)
{
    const std::optional<devicediscoverycore::DiscoveredDevice> device =
        devicediscoverycore::findByUniqueId(discovery_->devices(), sought_.uniqueId);
    if (!device) {
        if (searchIsOver) {
            giveUp();
        }
        return;
    }
    if (!searchIsOver && discovery_->isLookingUpHosts()) {
        return;  // a saved name may yet turn out to mean the very address it answered from
    }

    const bool oldAddressAnswers =
        connection_->isRestConnected() ||
        devicediscoverycore::answersAtAnyOf(*device, discovery_->hostAddresses());
    if (oldAddressAnswers) {
        giveUp();  // it is where it always was, so something else is wrong
        return;
    }

    if (!device->hostname.isEmpty()) {
        sought_.hostname = device->hostname;
    }
    ask(device->addresses.constFirst());
}

void DeviceRelocationCoordinator::ask(const QString &newAddress)
{
    discovery_->stop();
    phase_ = Phase::Asking;
    prompt_->ask(sought_.hostname.isEmpty() ? tr("Your device") : sought_.hostname, newAddress,
                 [this, newAddress](bool accepted) { onAnswer(accepted, newAddress); });
}

void DeviceRelocationCoordinator::onAnswer(bool accepted, const QString &newAddress)
{
    phase_ = Phase::Idle;
    if (!accepted) {
        releaseHeldErrorQuietly();  // the user knows; another dialog adds nothing
        return;
    }

    heldError_.reset();
    savedDevice_->moveTo(newAddress);
    if (connection_->state() != ConnectionState::Disconnected) {
        connection_->disconnectFromDevice();
    }
    connection_->setHost(newAddress);
    connection_->setPassword(savedDevice_->password(newAddress));
    connection_->connectToDevice();
}

void DeviceRelocationCoordinator::abandon()
{
    slowAttemptTimer_->stop();
    heldError_.reset();
    const Phase ending = std::exchange(phase_, Phase::Idle);
    if (ending == Phase::Searching) {
        discovery_->stop();
    } else if (ending == Phase::Asking) {
        prompt_->dismiss();
    }
}

void DeviceRelocationCoordinator::giveUp()
{
    phase_ = Phase::Idle;
    discovery_->stop();
    releaseHeldError();
}

void DeviceRelocationCoordinator::releaseHeldError()
{
    // An error dialog runs its own event loop, so everything must be settled before this
    if (const auto error = std::exchange(heldError_, std::nullopt)) {
        emit errorReported(error->category, error->severity, error->title, error->details);
    }
}

void DeviceRelocationCoordinator::releaseHeldErrorQuietly()
{
    if (heldError_) {
        heldError_->severity = ErrorSeverity::Warning;
        releaseHeldError();
    }
}
