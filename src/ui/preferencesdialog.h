#ifndef PREFERENCESDIALOG_H
#define PREFERENCESDIALOG_H

#include "videodisplaywidget.h"

#include "../core/devicediscoverycore.h"
#include "../services/irestclient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLineEdit>

class IDeviceDiscoveryService;
class QFormLayout;
class QLabel;
class QPushButton;
class SavedDeviceService;
class SonglengthsDatabaseService;
class HVSCMetadataService;
class GameBase64Service;
class DatabaseDownloadController;
class ConnectionTestHandler;

class PreferencesDialog : public QDialog
{
    Q_OBJECT

public:
    /**
     * @param savedDevice Where the device's address and password are kept (not owned).
     * @param parent Optional parent widget.
     */
    explicit PreferencesDialog(SavedDeviceService *savedDevice, QWidget *parent = nullptr);
    ~PreferencesDialog() override;

    /// Shows the saved settings, discarding whatever was typed since.
    void loadSettings();

    /// Enables Find Devices with the given service (not owned).
    void setDeviceDiscovery(IDeviceDiscoveryService *discovery);
    void setSonglengthsDatabase(SonglengthsDatabaseService *database);
    void setHVSCMetadataService(HVSCMetadataService *service);
    void setGameBase64Service(GameBase64Service *service);

private slots:
    void onAccept();
    void onTestConnection();
    void onFindDevices();

private:
    void setupUi();
    void saveSettings();

    /// Fills in a device picked in the finder, with a password that belongs to it.
    void useFoundDevice(const devicediscoverycore::DiscoveredDevice &device,
                        const QString &address);
    [[nodiscard]] QString passwordFor(const devicediscoverycore::DiscoveredDevice &device,
                                      const QString &address) const;

    SavedDeviceService *savedDevice_ = nullptr;
    IDeviceDiscoveryService *discovery_ = nullptr;

    // Device settings
    QFormLayout *deviceLayout_ = nullptr;
    QLineEdit *hostEdit_ = nullptr;
    QPushButton *findButton_ = nullptr;
    QLineEdit *passwordEdit_ = nullptr;
    QLabel *passwordHint_ = nullptr;
    QCheckBox *autoConnectCheck_ = nullptr;

    // Application settings
    QLineEdit *localDirEdit_ = nullptr;
    QComboBox *defaultDriveCombo_ = nullptr;
    QComboBox *mountModeCombo_ = nullptr;

    // View settings
    QComboBox *scalingModeCombo_ = nullptr;

    // Extracted controllers (owned via Qt parent)
    DatabaseDownloadController *downloadController_ = nullptr;
    ConnectionTestHandler *connectionTester_ = nullptr;
};

#endif  // PREFERENCESDIALOG_H
