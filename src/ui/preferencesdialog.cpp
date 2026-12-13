#include "preferencesdialog.h"

#include "connectiontesthandler.h"
#include "databasedownloadcontroller.h"
#include "devicefinderdialog.h"

#include "../services/c64urestclient.h"
#include "../services/saveddeviceservice.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

PreferencesDialog::PreferencesDialog(SavedDeviceService *savedDevice, QWidget *parent)
    : QDialog(parent), savedDevice_(savedDevice)
{
    Q_ASSERT(savedDevice_ && "SavedDeviceService is required");
    downloadController_ = new DatabaseDownloadController(this, this);
    connectionTester_ = new ConnectionTestHandler(this, nullptr, this);

    setWindowTitle(tr("Preferences"));
    setupUi();
    loadSettings();
}

PreferencesDialog::~PreferencesDialog() = default;

void PreferencesDialog::setupUi()
{
    auto *mainLayout = new QVBoxLayout(this);

    // Two-column layout: settings on left, databases on right
    auto *columnsLayout = new QHBoxLayout();

    // ========== LEFT COLUMN: Settings ==========
    auto *leftColumn = new QVBoxLayout();

    // Device settings group
    auto *deviceGroup = new QGroupBox(tr("Device Connection"));
    deviceLayout_ = new QFormLayout(deviceGroup);

    auto *hostLayout = new QHBoxLayout();
    hostEdit_ = new QLineEdit();
    hostEdit_->setObjectName(QStringLiteral("HostEdit"));
    hostEdit_->setPlaceholderText(tr("e.g., 192.168.1.100 or c64u"));
    hostLayout->addWidget(hostEdit_);
    findButton_ = new QPushButton(tr("Find Devices..."));
    findButton_->setObjectName(QStringLiteral("FindDevicesButton"));
    findButton_->setToolTip(tr("Look for Ultimate devices on your network"));
    findButton_->setVisible(false);  // until there is something to search with
    connect(findButton_, &QPushButton::clicked, this, &PreferencesDialog::onFindDevices);
    hostLayout->addWidget(findButton_);
    deviceLayout_->addRow(tr("Host:"), hostLayout);

    passwordEdit_ = new QLineEdit();
    passwordEdit_->setObjectName(QStringLiteral("PasswordEdit"));
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText(tr("Leave empty if not configured"));
    deviceLayout_->addRow(tr("Password:"), passwordEdit_);

    passwordHint_ = new QLabel(tr("This device needs its network password."));
    passwordHint_->setObjectName(QStringLiteral("PasswordHint"));
    deviceLayout_->addRow("", passwordHint_);
    deviceLayout_->setRowVisible(passwordHint_, false);
    connect(passwordEdit_, &QLineEdit::textEdited, this,
            [this]() { deviceLayout_->setRowVisible(passwordHint_, false); });

    auto *testButton = new QPushButton(tr("Test Connection"));
    connect(testButton, &QPushButton::clicked, this, &PreferencesDialog::onTestConnection);
    deviceLayout_->addRow("", testButton);

    autoConnectCheck_ = new QCheckBox(tr("Connect automatically on startup"));
    deviceLayout_->addRow("", autoConnectCheck_);

    leftColumn->addWidget(deviceGroup);

    // Application settings group
    auto *appGroup = new QGroupBox(tr("Application"));
    auto *appLayout = new QFormLayout(appGroup);

    auto *pathLayout = new QHBoxLayout();
    localDirEdit_ = new QLineEdit();
    localDirEdit_->setReadOnly(true);
    pathLayout->addWidget(localDirEdit_);

    auto *browseButton = new QPushButton(tr("Browse..."));
    connect(browseButton, &QPushButton::clicked, this, [this]() {
        QString path = QFileDialog::getExistingDirectory(this, tr("Select Local Directory"),
                                                         localDirEdit_->text());
        if (!path.isEmpty()) {
            localDirEdit_->setText(path);
        }
    });
    pathLayout->addWidget(browseButton);

    appLayout->addRow(tr("Local Directory:"), pathLayout);

    leftColumn->addWidget(appGroup);

    // Drive settings group
    auto *driveGroup = new QGroupBox(tr("Drive Defaults"));
    auto *driveLayout = new QFormLayout(driveGroup);

    defaultDriveCombo_ = new QComboBox();
    defaultDriveCombo_->addItem(tr("Drive A"));
    defaultDriveCombo_->addItem(tr("Drive B"));
    driveLayout->addRow(tr("Default Drive:"), defaultDriveCombo_);

    mountModeCombo_ = new QComboBox();
    mountModeCombo_->addItem(tr("Read/Write"), "readwrite");
    mountModeCombo_->addItem(tr("Read Only"), "readonly");
    mountModeCombo_->addItem(tr("Unlinked"), "unlinked");
    driveLayout->addRow(tr("Mount Mode:"), mountModeCombo_);

    leftColumn->addWidget(driveGroup);

    // View settings group
    auto *viewGroup = new QGroupBox(tr("Video Display"));
    auto *viewLayout = new QFormLayout(viewGroup);

    scalingModeCombo_ = new QComboBox();
    scalingModeCombo_->addItem(tr("Sharp (Nearest Neighbor)"),
                               static_cast<int>(VideoDisplayWidget::ScalingMode::Sharp));
    scalingModeCombo_->addItem(tr("Smooth (Bilinear)"),
                               static_cast<int>(VideoDisplayWidget::ScalingMode::Smooth));
    scalingModeCombo_->addItem(tr("Integer (Pixel Perfect)"),
                               static_cast<int>(VideoDisplayWidget::ScalingMode::Integer));
    viewLayout->addRow(tr("Scaling Mode:"), scalingModeCombo_);

    leftColumn->addWidget(viewGroup);
    leftColumn->addStretch();

    columnsLayout->addLayout(leftColumn);

    // ========== RIGHT COLUMN: Databases ==========
    auto *rightColumn = new QVBoxLayout();
    rightColumn->addWidget(downloadController_->createWidgets());

    columnsLayout->addLayout(rightColumn);

    mainLayout->addLayout(columnsLayout);

    // Buttons at the bottom
    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &PreferencesDialog::onAccept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(buttonBox);

    setMinimumWidth(700);
}

void PreferencesDialog::loadSettings()
{
    QSettings settings;

    const QString host = savedDevice_->host();
    hostEdit_->setText(host);
    passwordEdit_->setText(savedDevice_->password(host));
    deviceLayout_->setRowVisible(passwordHint_, false);

    autoConnectCheck_->setChecked(settings.value("device/autoConnect", false).toBool());

    QString homePath = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    localDirEdit_->setText(settings.value("directories/local", homePath).toString());

    defaultDriveCombo_->setCurrentIndex(settings.value("drive/defaultDrive", 0).toInt());

    QString mountMode = settings.value("drive/mountMode", "readwrite").toString();
    int mountIndex = mountModeCombo_->findData(mountMode);
    if (mountIndex >= 0) {
        mountModeCombo_->setCurrentIndex(mountIndex);
    }

    int scalingMode =
        settings
            .value("view/scalingMode", static_cast<int>(VideoDisplayWidget::ScalingMode::Integer))
            .toInt();
    int scalingIndex = scalingModeCombo_->findData(scalingMode);
    if (scalingIndex >= 0) {
        scalingModeCombo_->setCurrentIndex(scalingIndex);
    }
}

void PreferencesDialog::saveSettings()
{
    QSettings settings;

    const QString host = hostEdit_->text().trimmed();
    savedDevice_->setHost(host);
    savedDevice_->setPassword(host, passwordEdit_->text());

    settings.remove("device/password");

    settings.setValue("device/autoConnect", autoConnectCheck_->isChecked());
    settings.setValue("directories/local", localDirEdit_->text());
    settings.setValue("drive/defaultDrive", defaultDriveCombo_->currentIndex());
    settings.setValue("drive/mountMode", mountModeCombo_->currentData().toString());
    settings.setValue("view/scalingMode", scalingModeCombo_->currentData().toInt());
}

void PreferencesDialog::onAccept()
{
    saveSettings();
    accept();
}

void PreferencesDialog::onTestConnection()
{
    connectionTester_->startTest(hostEdit_->text().trimmed(), passwordEdit_->text());
}

void PreferencesDialog::setDeviceDiscovery(IDeviceDiscoveryService *discovery)
{
    discovery_ = discovery;
    findButton_->setVisible(discovery_ != nullptr);
}

void PreferencesDialog::onFindDevices()
{
    auto *finder = new DeviceFinderDialog(discovery_, hostEdit_->text().trimmed(), this);
    finder->setAttribute(Qt::WA_DeleteOnClose);
    connect(finder, &QDialog::accepted, this, [this, finder]() {
        useFoundDevice(finder->selectedDevice(), finder->selectedAddress());
    });
    // Left behind, it would be off the screen and still keep every click from the main window
    connect(this, &QDialog::finished, finder, &QDialog::reject);
    finder->open();
}

void PreferencesDialog::useFoundDevice(const devicediscoverycore::DiscoveredDevice &device,
                                       const QString &address)
{
    if (address.isEmpty()) {
        return;
    }

    passwordEdit_->setText(passwordFor(device, address));  // reads the host being replaced
    hostEdit_->setText(address);

    const bool passwordMissing = device.passwordProtected && passwordEdit_->text().isEmpty();
    deviceLayout_->setRowVisible(passwordHint_, passwordMissing);
    if (passwordMissing) {
        passwordEdit_->setFocus();
    }
}

QString PreferencesDialog::passwordFor(const devicediscoverycore::DiscoveredDevice &device,
                                       const QString &address) const
{
    const QString currentHost = hostEdit_->text().trimmed();
    const QString knownId = savedDevice_->identityAt(currentHost).uniqueId;
    const bool canCompareIds = !knownId.isEmpty() && !device.uniqueId.isEmpty();
    const bool isCurrentDevice =
        canCompareIds ? device.uniqueId == knownId : device.addresses.contains(currentHost);

    if (isCurrentDevice && !passwordEdit_->text().isEmpty()) {
        return passwordEdit_->text();
    }
    if (!isCurrentDevice && address == currentHost) {
        return {};  // Another device has taken over the address; the stored password is not its own
    }
    return savedDevice_->password(address);
}

void PreferencesDialog::setSonglengthsDatabase(SonglengthsDatabaseService *database)
{
    downloadController_->setSonglengthsDatabase(database);
}

void PreferencesDialog::setHVSCMetadataService(HVSCMetadataService *service)
{
    downloadController_->setHVSCMetadataService(service);
}

void PreferencesDialog::setGameBase64Service(GameBase64Service *service)
{
    downloadController_->setGameBase64Service(service);
}
