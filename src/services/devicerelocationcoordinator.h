#ifndef DEVICERELOCATIONCOORDINATOR_H
#define DEVICERELOCATIONCOORDINATOR_H

#include "deviceconnectionmanager.h"
#include "idevicediscoveryservice.h"
#include "ierroremitter.h"
#include "saveddeviceservice.h"

#include <QString>
#include <QTimer>

#include <chrono>
#include <optional>

class IRelocationPrompt;

/**
 * @brief Offers to follow the saved device when its address has changed.
 *
 * Remembers who answered on every successful connection. When a later attempt to reach
 * the saved host drags on or fails, it looks for that device on the network and, if it
 * answers from another address, asks the user whether to connect there instead.
 *
 * It also passes on the errors of the connection it watches, so register this with
 * ErrorHandler and not the DeviceConnectionManager. That lets it hold a failed attempt's
 * error back while it looks, so the user gets one question instead of an error dialog
 * followed by a question.
 */
class DeviceRelocationCoordinator : public IErrorEmitter
{
    Q_OBJECT

public:
    /// How long an attempt may go unanswered before the search starts alongside it.
    static constexpr std::chrono::milliseconds SlowAttemptDelay{2000};

    /**
     * @param connection The connection to watch (not owned).
     * @param discovery The service to search with (not owned).
     * @param savedDevice The device that r64u connects to (not owned).
     * @param prompt Asks the user (not owned).
     * @param parent Optional Qt parent.
     */
    DeviceRelocationCoordinator(DeviceConnectionManager *connection,
                                IDeviceDiscoveryService *discovery, SavedDeviceService *savedDevice,
                                IRelocationPrompt *prompt, QObject *parent = nullptr);

    /**
     * @brief Turns the offers on or off; turning them off ends a search or question.
     *
     * Off while the user is choosing a device in Preferences, and while quitting.
     */
    void setEnabled(bool enabled);

signals:
    /// A search for the saved device has started.
    void lookingForDevice(const QString &deviceName);

private:
    enum class Phase {
        Idle,
        Searching,  ///< The network has been asked where the device is
        Asking,     ///< The question is on the screen
    };

    /// An error that waits for the outcome of the search.
    struct HeldError
    {
        ErrorCategory category;
        ErrorSeverity severity;
        QString title;
        QString details;
    };

    void onStateChanged(DeviceConnectionManager::ConnectionState state);
    void onConnected();
    void onCancelled();
    void onSlowAttempt();
    void onConnectionError(ErrorCategory category, ErrorSeverity severity, const QString &title,
                           const QString &details);
    void onDevicesChanged();
    void onSearchFinished();

    /// Starts looking for the device, unless it is unknown or this attempt has had its search.
    bool startSearch();
    void considerOffer(bool searchIsOver);
    void ask(const QString &newAddress);
    void onAnswer(bool accepted, const QString &newAddress);

    /// Ends a search or question and forgets the held error.
    void abandon();
    /// Ends the search without a question and passes the held error on.
    void giveUp();
    void releaseHeldError();
    /// Passes the held error on for the status bar and the log only.
    void releaseHeldErrorQuietly();

    DeviceConnectionManager *connection_ = nullptr;
    IDeviceDiscoveryService *discovery_ = nullptr;
    SavedDeviceService *savedDevice_ = nullptr;
    IRelocationPrompt *prompt_ = nullptr;
    QTimer *slowAttemptTimer_ = nullptr;

    bool enabled_ = true;
    Phase phase_ = Phase::Idle;
    bool searchedThisAttempt_ = false;
    QString attemptHost_;
    SavedDeviceService::Identity sought_;
    std::optional<HeldError> heldError_;
};

#endif  // DEVICERELOCATIONCOORDINATOR_H
