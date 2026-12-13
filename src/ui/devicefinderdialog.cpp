#include "devicefinderdialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

using devicediscoverycore::DiscoveredDevice;

namespace {

enum Column { ProductColumn, HostnameColumn, FirmwareColumn, AddressColumn, ColumnCount };

constexpr QSize InitialSize(640, 400);
constexpr int ProgressBarHeight = 6;

/// Replies come from the network, so no label here may read its text as markup.
QLabel *plainTextLabel(const QString &objectName)
{
    auto *label = new QLabel();
    label->setObjectName(objectName);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

}  // namespace

DeviceFinderDialog::DeviceFinderDialog(IDeviceDiscoveryService *discovery,
                                       const QString &currentHost, QWidget *parent)
    : QDialog(parent), discovery_(discovery), currentHost_(currentHost)
{
    setWindowTitle(tr("Find Devices"));
    setupUi();

    connect(discovery_, &IDeviceDiscoveryService::devicesChanged, this,
            &DeviceFinderDialog::onDevicesChanged);
    connect(discovery_, &IDeviceDiscoveryService::finished, this,
            &DeviceFinderDialog::onSearchFinished);
    startSearch();
}

void DeviceFinderDialog::setupUi()
{
    auto *layout = new QVBoxLayout(this);

    statusLabel_ = plainTextLabel(QStringLiteral("SearchStatus"));
    layout->addWidget(statusLabel_);

    progressBar_ = new QProgressBar();
    progressBar_->setRange(0, 0);  // busy, without an end in sight
    progressBar_->setTextVisible(false);
    progressBar_->setFixedHeight(ProgressBarHeight);
    QSizePolicy progressPolicy = progressBar_->sizePolicy();
    progressPolicy.setRetainSizeWhenHidden(true);
    progressBar_->setSizePolicy(progressPolicy);
    layout->addWidget(progressBar_);

    deviceList_ = new QTreeWidget();
    deviceList_->setObjectName(QStringLiteral("DeviceList"));
    deviceList_->setColumnCount(ColumnCount);
    deviceList_->setHeaderLabels({tr("Device"), tr("Name"), tr("Firmware"), tr("Address")});
    deviceList_->setRootIsDecorated(false);
    deviceList_->setAlternatingRowColors(true);
    deviceList_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    deviceList_->header()->setStretchLastSection(true);
    connect(deviceList_, &QTreeWidget::itemSelectionChanged, this,
            &DeviceFinderDialog::onSelectionChanged);
    connect(deviceList_, &QTreeWidget::itemDoubleClicked, this, &QDialog::accept);
    layout->addWidget(deviceList_, 1);

    addressRow_ = new QWidget();
    auto *addressLayout = new QHBoxLayout(addressRow_);
    addressLayout->setContentsMargins(0, 0, 0, 0);
    addressLayout->addWidget(new QLabel(tr("Connect to:")));
    addressCombo_ = new QComboBox();
    addressCombo_->setObjectName(QStringLiteral("AddressCombo"));
    connect(addressCombo_, &QComboBox::activated, this,
            [this]() { chosenAddress_ = addressCombo_->currentText(); });
    addressLayout->addWidget(addressCombo_);
    QLabel *addressNote = plainTextLabel(QStringLiteral("AddressNote"));
    addressNote->setText(tr("This device answers at several addresses, as it does with both a "
                            "cable and Wi-Fi. Watching its video needs the wired one."));
    addressLayout->addWidget(addressNote, 1);
    layout->addWidget(addressRow_);

    adviceLabel_ = plainTextLabel(QStringLiteral("SearchAdvice"));
    layout->addWidget(adviceLabel_);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Cancel);
    searchButton_ = buttonBox->addButton(tr("Search Again"), QDialogButtonBox::ActionRole);
    searchButton_->setObjectName(QStringLiteral("SearchAgainButton"));
    useButton_ = buttonBox->addButton(tr("Use"), QDialogButtonBox::AcceptRole);
    useButton_->setObjectName(QStringLiteral("UseDeviceButton"));
    useButton_->setDefault(true);
    connect(searchButton_, &QPushButton::clicked, this, &DeviceFinderDialog::startSearch);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttonBox);

    resize(InitialSize);
    onSelectionChanged();
}

void DeviceFinderDialog::startSearch()
{
    deviceList_->clear();
    showSearching(true);
    discovery_->start({currentHost_});
}

void DeviceFinderDialog::onDevicesChanged()
{
    // Devices keep their place, so each row stays the same device
    const QList<DiscoveredDevice> devices = discovery_->devices();
    for (int row = 0; row < devices.size(); ++row) {
        if (row == deviceList_->topLevelItemCount()) {
            deviceList_->addTopLevelItem(new QTreeWidgetItem());
        }
        const DiscoveredDevice &device = devices.at(row);
        QTreeWidgetItem *item = deviceList_->topLevelItem(row);
        item->setText(ProductColumn, devicediscoverycore::productName(device));
        item->setText(HostnameColumn, device.hostname);
        item->setText(FirmwareColumn, device.firmwareVersion);
        item->setText(AddressColumn, device.addresses.join(QStringLiteral(", ")));
    }

    if (!deviceList_->currentItem() && deviceList_->topLevelItemCount() > 0) {
        deviceList_->setCurrentItem(deviceList_->topLevelItem(0));
    }
    onSelectionChanged();  // the selected device may have gained an address
}

void DeviceFinderDialog::onSearchFinished(IDeviceDiscoveryService::Outcome outcome)
{
    showSearching(false);

    const qsizetype count = discovery_->devices().size();
    if (count > 0) {
        statusLabel_->setText(count == 1 ? tr("Found 1 device.")
                                         : tr("Found %1 devices.").arg(count));
        return;
    }

#ifdef Q_OS_MACOS
    const QString permission =
        tr("r64u is allowed in System Settings, under Privacy & Security, Local Network");
#else
    const QString permission = tr("this computer's firewall lets r64u through");
#endif

    if (outcome == IDeviceDiscoveryService::Outcome::NothingSent) {
        statusLabel_->setText(tr("The search could not be sent."));
        showAdvice(tr("Nothing left this computer, so no device can have answered. Check that:\n"
                      "• this computer is connected to your network\n"
                      "• %1")
                       .arg(permission));
        return;
    }
    statusLabel_->setText(tr("No device answered."));
    showAdvice(tr("Check that:\n"
                  "• the device is on, and on the same network as this computer, by cable "
                  "or Wi-Fi\n"
                  "• an Ultimate 64 or 1541 Ultimate II has firmware 3.11 or newer\n"
                  "• \"Ultimate Ident Service\" is on in the device's Network Settings\n"
                  "• %1\n\n"
                  "You can also close this window and type the device's address yourself.")
                   .arg(permission));
}

void DeviceFinderDialog::onSelectionChanged()
{
    const DiscoveredDevice device = selectedDevice();
    useButton_->setEnabled(!device.addresses.isEmpty());
    addressRow_->setVisible(device.addresses.size() > 1);

    const QStringList &addresses = device.addresses;
    QString address = addresses.contains(currentHost_) ? currentHost_ : addresses.value(0);
    if (addresses.contains(chosenAddress_)) {
        address = chosenAddress_;
    }
    addressCombo_->clear();
    addressCombo_->addItems(addresses);
    addressCombo_->setCurrentText(address);
}

void DeviceFinderDialog::showSearching(bool searching)
{
    searchButton_->setEnabled(!searching);
    progressBar_->setVisible(searching);
    if (searching) {
        statusLabel_->setText(tr("Looking for devices on your network..."));
    }
    adviceLabel_->hide();
}

void DeviceFinderDialog::showAdvice(const QString &advice)
{
    adviceLabel_->setText(advice);
    adviceLabel_->show();
}

DiscoveredDevice DeviceFinderDialog::selectedDevice() const
{
    const QList<QTreeWidgetItem *> selected = deviceList_->selectedItems();
    if (selected.isEmpty()) {
        return {};
    }
    return discovery_->devices().value(deviceList_->indexOfTopLevelItem(selected.constFirst()));
}

QString DeviceFinderDialog::selectedAddress() const
{
    return addressCombo_->currentText();
}

void DeviceFinderDialog::done(int result)
{
    discovery_->stop();
    QDialog::done(result);
}
