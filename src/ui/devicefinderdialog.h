#ifndef DEVICEFINDERDIALOG_H
#define DEVICEFINDERDIALOG_H

#include "core/devicediscoverycore.h"
#include "services/idevicediscoveryservice.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTreeWidget;

/**
 * @brief Searches the network for devices and lets the user pick one.
 *
 * Starts searching at once and fills as devices answer. When accepted,
 * selectedDevice() and selectedAddress() say what was picked.
 */
class DeviceFinderDialog : public QDialog
{
    Q_OBJECT

public:
    /**
     * @param discovery The service to search with (not owned).
     * @param currentHost The host in use now: asked directly as well, and preferred when
     *        its device answers at several addresses.
     * @param parent Optional parent widget.
     */
    DeviceFinderDialog(IDeviceDiscoveryService *discovery, const QString &currentHost,
                       QWidget *parent = nullptr);

    /// The picked device; has no addresses when nothing is selected.
    [[nodiscard]] devicediscoverycore::DiscoveredDevice selectedDevice() const;

    /// The address to connect to; empty when nothing is selected.
    [[nodiscard]] QString selectedAddress() const;

    /// Ends the search with the dialog.
    void done(int result) override;

private:
    void setupUi();
    void startSearch();
    void onDevicesChanged();
    void onSearchFinished(IDeviceDiscoveryService::Outcome outcome);
    void onSelectionChanged();
    void showSearching(bool searching);
    void showAdvice(const QString &advice);

    IDeviceDiscoveryService *discovery_ = nullptr;
    QString currentHost_;
    QString chosenAddress_;  ///< Picked by the user from a device's several addresses

    QLabel *statusLabel_ = nullptr;
    QProgressBar *progressBar_ = nullptr;
    QTreeWidget *deviceList_ = nullptr;
    QWidget *addressRow_ = nullptr;
    QComboBox *addressCombo_ = nullptr;
    QLabel *adviceLabel_ = nullptr;
    QPushButton *searchButton_ = nullptr;
    QPushButton *useButton_ = nullptr;
};

#endif  // DEVICEFINDERDIALOG_H
