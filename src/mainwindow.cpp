#include "mainwindow.h"

#include "models/remotefilemodel.h"
#include "models/transferqueue.h"
#include "services/configfileloaderservice.h"
#include "services/configurationservice.h"
#include "services/deviceactionservice.h"
#include "services/deviceconnectionmanager.h"
#include "services/devicerelocationcoordinator.h"
#include "services/errorhandler.h"
#include "services/explorepanelservices.h"
#include "services/favoritesservice.h"
#include "services/filepreviewservice.h"
#include "services/gamebase64service.h"
#include "services/hvscmetadataservice.h"
#include "services/idevicediscoveryservice.h"
#include "services/playlistservice.h"
#include "services/remotefileoperations.h"
#include "services/screenshotservice.h"
#include "services/servicefactory.h"
#include "services/songlengthsdatabaseservice.h"
#include "services/statusmessageservice.h"
#include "services/streamingservice.h"
#include "services/transferservice.h"
#include "services/videorecordingservice.h"
#include "ui/configpanel.h"
#include "ui/connectionstatuswidget.h"
#include "ui/connectionuicontroller.h"
#include "ui/dialogerrorpresenter.h"
#include "ui/explorepanel.h"
#include "ui/menubarbuilder.h"
#include "ui/panelcoordinator.h"
#include "ui/preferencesdialog.h"
#include "ui/systemcommandcontroller.h"
#include "ui/systemtoolbarbuilder.h"
#include "ui/transferpanel.h"
#include "ui/viewpanel.h"
#include "utils/logging.h"

#include <QCloseEvent>
#include <QFileInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>

namespace {

/// Margins around the mode tabs when the window chrome is showing.
const QMargins kCentralMargins(8, 16, 8, 8);

/// Version tag for the saved toolbar/dock layout. Bump it whenever the
/// toolbars or docks change in a way an older saved layout would misplace.
/// Version 1: toolbars are named; version 0 layouts held unnamed toolbars,
/// which Qt 6.11 applies to the wrong toolbar, squeezing it to the right.
constexpr int kWindowStateVersion = 1;

}  // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    services_ = new ServiceFactory(this);
    services_->setErrorPresenter(new DialogErrorPresenter(this));

    deviceConnection_ = services_->deviceConnection();
    remoteFileModel_ = services_->remoteFileModel();
    transferQueue_ = services_->transferQueue();
    configFileLoader_ = services_->configFileLoader();
    filePreviewService_ = services_->filePreviewService();
    transferService_ = services_->transferService();
    errorHandler_ = services_->errorHandler();
    statusMessageService_ = services_->statusMessageService();
    favoritesService_ = services_->favoritesService();
    playlistService_ = services_->playlistService();
    metadataBundle_ = services_->metadataBundle();
    systemCommandController_ = services_->systemCommandController();

    setupUi();
    setupMenuBar();
    setupSystemToolBar();
    setupStatusBar();
    setupPanels(services_);
    setupConnections();

    switchToMode(Mode::ExploreRun);
    updateWindowTitle();
    connectionUiController_->updateAll();
    loadSettings();

    resize(1024, 768);
    setMinimumSize(800, 600);
}

MainWindow::~MainWindow()
{
    saveSettings();
    destroyServiceUsersThenServices();
}

void MainWindow::destroyServiceUsersThenServices()
{
    // ServiceFactory is this window's first child, so ~QWidget would destroy
    // the services before the panels, toolbar and coordinators that point at
    // them. Tear down in dependency order instead, while this window is whole.

    // Stop reacting to the services first: this window's slots reach into the
    // panels, which are about to go, and a service may notify on its way out.
    disconnect(services_, nullptr, this, nullptr);
    for (QObject *service : services_->findChildren<QObject *>()) {
        disconnect(service, nullptr, this, nullptr);
    }

    delete relocationCoordinator_;   // device connection and discovery
    delete panelCoordinator_;        // panels and services
    delete connectionUiController_;  // device connection, status widget, toolbar and menu actions
    delete preferencesDialog_;       // metadata services
    delete takeCentralWidget();      // the panels, and the streaming services ViewPanel owns
    delete systemToolBar_;           // connection status widget
    delete services_;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Closing the main window quits the app. Errors from here on (say, an
    // unreachable device refusing the stop commands) are logged and shown in
    // the status bar, but a modal dialog would stall the quit.
    errorHandler_->setPresenter(nullptr);
    relocationCoordinator_->setEnabled(false);

    // The device streams until told to stop, and it can only be told while the
    // event loop runs; once it has exited, the stop commands never leave.
    constexpr std::chrono::milliseconds deviceStopTimeout{1500};
    if (StreamingService *streaming = viewPanel_->streamingService()) {
        streaming->stopStreamingBeforeExit(deviceStopTimeout);
    }

    QMainWindow::closeEvent(event);
}

void MainWindow::setupUi()
{
    // Create container with top margin for spacing below toolbar
    auto *centralContainer = new QWidget(this);
    auto *layout = new QVBoxLayout(centralContainer);
    layout->setContentsMargins(kCentralMargins);
    layout->setSpacing(0);

    // Create tabbed mode widget
    // Note: Signal connection is deferred to PanelCoordinator to avoid
    // triggering onModeChanged before all widgets are initialized
    modeTabWidget_ = new QTabWidget();
    layout->addWidget(modeTabWidget_);

    setCentralWidget(centralContainer);
}

void MainWindow::setupMenuBar()
{
    fullScreenAction_ = new QAction(tr("Enter Full Screen"), this);
    fullScreenAction_->setObjectName(QStringLiteral("FullScreenAction"));
    fullScreenAction_->setToolTip(tr("Watch the C64 on the whole screen"));
#ifdef Q_OS_MACOS
    fullScreenAction_->setShortcut(QKeySequence::FullScreen);
#else
    fullScreenAction_->setShortcut(QKeySequence(Qt::Key_F11));
#endif
    connect(fullScreenAction_, &QAction::triggered, this, &MainWindow::toggleFullScreen);

    // Escape leaves full screen from anywhere in the window; armed only while in it
    exitFullScreenShortcut_ = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    exitFullScreenShortcut_->setContext(Qt::ApplicationShortcut);
    exitFullScreenShortcut_->setEnabled(false);
    connect(exitFullScreenShortcut_, &QShortcut::activated, this,
            [this]() { setFullScreen(false); });

    refreshAction_ =
        MenuBarBuilder::build(this, systemCommandController_, modeTabWidget_, fullScreenAction_);
}

void MainWindow::setupSystemToolBar()
{
    systemToolBar_ = addToolBar(tr("System"));
    systemToolBar_->setObjectName(QStringLiteral("SystemToolBar"));  // keys its saved state
    systemToolBar_->setMovable(false);
    systemToolBar_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto result = SystemToolBarBuilder::build(this, systemToolBar_, deviceConnection_,
                                              systemCommandController_, refreshAction_);
    connectAction_ = result.connectAction;
    resetAction_ = result.resetAction;
    rebootAction_ = result.rebootAction;
    pauseAction_ = result.pauseAction;
    resumeAction_ = result.resumeAction;
    menuAction_ = result.menuAction;
    powerOffAction_ = result.powerOffAction;
    connectionStatus_ = result.connectionStatus;
    connectionUiController_ = result.connectionUiController;

    // Wire actions that need private MainWindow slots
    connect(connectAction_, &QAction::triggered, this, [this]() {
        DeviceConnectionManager::ConnectionState state = deviceConnection_->state();
        if (state == DeviceConnectionManager::ConnectionState::Disconnected) {
            onConnect();
        } else {
            onDisconnect();
        }
    });
    connect(powerOffAction_, &QAction::triggered, this, &MainWindow::onPowerOff);
    connect(result.prefsAction, &QAction::triggered, this, &MainWindow::onPreferences);

    // Update window title when connection UI changes
    connect(connectionUiController_, &ConnectionUIController::windowTitleUpdateNeeded, this,
            &MainWindow::updateWindowTitle);
}

void MainWindow::setupStatusBar()
{
    // Connect StatusMessageService to statusBar
    connect(statusMessageService_, &StatusMessageService::displayMessage, statusBar(),
            &QStatusBar::showMessage);

    statusMessageService_->showInfo(tr("Ready"));
}

void MainWindow::setupPanels(ServiceFactory *services)
{
    // Create mode panels with their dependencies
    ExplorePanelServices exploreSvcs;
    exploreSvcs.deviceActionService = services->deviceActionService();
    exploreSvcs.configLoader = configFileLoader_;
    exploreSvcs.previewService = filePreviewService_;
    exploreSvcs.favoritesService = favoritesService_;
    exploreSvcs.playlistService = playlistService_;
    explorePanel_ =
        new ExplorePanel(deviceConnection_, remoteFileModel_, exploreSvcs, errorHandler_);
    explorePanel_->setMetadataServices(metadataBundle_);
    transferPanel_ = new TransferPanel(deviceConnection_, remoteFileModel_, transferService_,
                                       services->remoteFileOperations(), errorHandler_);
    viewPanel_ = new ViewPanel(deviceConnection_, errorHandler_);

    // Create and inject streaming services into ViewPanel
    auto *streamingService = StreamingService::createDefault(deviceConnection_, viewPanel_);
    auto *recordingService = new VideoRecordingService(viewPanel_);
    recordingService->connectToStreaming(streamingService);
    viewPanel_->setStreamingService(streamingService);
    viewPanel_->setRecordingService(recordingService);
    viewPanel_->setScreenshotService(new ScreenshotService(viewPanel_));
    viewPanel_->setFullScreenAction(fullScreenAction_);

    // Streaming error routing is handled via ErrorHandler::connectSources() in setupConnections()

    configPanel_ = new ConfigPanel(services->configurationService(), errorHandler_);

    // Wire up the streaming service for auto stream start/stop
    playlistService_->setStreamingService(viewPanel_->streamingService());
    explorePanel_->setStreamingService(viewPanel_->streamingService());

    // Add panels to tab widget
    modeTabWidget_->addTab(explorePanel_, tr("Explore/Run"));
    modeTabWidget_->addTab(transferPanel_, tr("Transfer"));
    modeTabWidget_->addTab(viewPanel_, tr("View"));
    modeTabWidget_->addTab(configPanel_, tr("Config"));

    // Connect ExplorePanel drive eject signals to SystemCommandController
    connect(explorePanel_, &ExplorePanel::ejectDriveARequested, systemCommandController_,
            &SystemCommandController::onEjectDriveA);
    connect(explorePanel_, &ExplorePanel::ejectDriveBRequested, systemCommandController_,
            &SystemCommandController::onEjectDriveB);

    // Create PanelCoordinator to handle panel signal wiring and mode coordination
    panelCoordinator_ =
        new PanelCoordinator(explorePanel_, transferPanel_, viewPanel_, configPanel_,
                             deviceConnection_, remoteFileModel_, transferService_,
                             statusMessageService_, errorHandler_, modeTabWidget_, this);

    // PanelCoordinator signals for window title and actions
    connect(panelCoordinator_, &PanelCoordinator::windowTitleUpdateNeeded, this,
            &MainWindow::updateWindowTitle);
    connect(panelCoordinator_, &PanelCoordinator::actionsUpdateNeeded, this,
            [this]() { connectionUiController_->updateAll(); });
}

void MainWindow::setupConnections()
{
    relocationCoordinator_ = new DeviceRelocationCoordinator(
        deviceConnection_, services_->deviceDiscovery(), &savedDevice_, &relocationPrompt_, this);
    connect(relocationCoordinator_, &DeviceRelocationCoordinator::lookingForDevice, this,
            [this](const QString &deviceName) {
                statusMessageService_->showInfo(
                    tr("Looking for %1 on the network...").arg(deviceName));
            });

    // Route all error signals through the centralized error handler. The connection's own
    // errors come by way of the relocation coordinator, so the connection is not a source.
    errorHandler_->registerSource(relocationCoordinator_);
    errorHandler_->registerSource(services_->deviceDiscovery());
    errorHandler_->registerSource(&savedDevice_);
    StreamingService *ss = viewPanel_->streamingService();
    errorHandler_->connectSources(
        nullptr, deviceConnection_->restClient(), remoteFileModel_, deviceConnection_->ftpClient(),
        filePreviewService_, configFileLoader_, transferService_,
        metadataBundle_.songlengthsDatabase, metadataBundle_.hvscMetadataService,
        metadataBundle_.gameBase64Service, transferPanel_->fileOperations(), ss,
        ss ? ss->audioPlayback() : nullptr, viewPanel_->recordingService(),
        ss ? ss->keyboardInput() : nullptr, playlistService_);

    // Connection lifecycle signals (navigation / model management)
    connect(deviceConnection_, &DeviceConnectionManager::stateChanged, this,
            &MainWindow::onConnectionStateChanged);
    connect(deviceConnection_, &DeviceConnectionManager::driveInfoUpdated, this,
            &MainWindow::onDriveInfoUpdated);

    // Config file loader loading started notification
    connect(configFileLoader_, &ConfigFileLoaderService::loadStarted, this,
            [this](const QString &path) {
                statusMessageService_->showInfo(
                    tr("Loading configuration: %1...").arg(QFileInfo(path).fileName()));
            });
}

void MainWindow::switchToMode(Mode mode)
{
    currentMode_ = mode;

    int pageIndex = 0;
    switch (mode) {
    case Mode::ExploreRun:
        pageIndex = 0;
        break;
    case Mode::Transfer:
        pageIndex = 1;
        break;
    case Mode::View:
        pageIndex = 2;
        break;
    case Mode::Config:
        pageIndex = 3;
        break;
    }
    modeTabWidget_->setCurrentIndex(pageIndex);

    updateWindowTitle();
    if (connectionUiController_) {
        connectionUiController_->updateAll();
    }
}

void MainWindow::toggleFullScreen()
{
    setFullScreen(!fullScreen_);
}

void MainWindow::setFullScreen(bool on)
{
    if (fullScreen_ == on) {
        return;
    }
    fullScreen_ = on;

    if (on) {
        stateBeforeFullScreen_ = windowState() & ~Qt::WindowFullScreen;
        switchToMode(Mode::View);
        showFullScreen();
    } else {
        setWindowState(stateBeforeFullScreen_);
    }

    // Only the C64's screen stays: no toolbar, tabs, status bar or margins
    systemToolBar_->setVisible(!on);
    modeTabWidget_->tabBar()->setVisible(!on);
    statusBar()->setVisible(!on);
    centralWidget()->layout()->setContentsMargins(on ? QMargins() : kCentralMargins);
    viewPanel_->setChromeHidden(on);

    exitFullScreenShortcut_->setEnabled(on);
    fullScreenAction_->setText(on ? tr("Exit Full Screen") : tr("Enter Full Screen"));
    if (on) {
        viewPanel_->focusVideoDisplay();
    }
}

QString MainWindow::titleFor(const QString &connectedHostname)
{
    if (connectedHostname.isEmpty()) {
        return QStringLiteral("r64u");
    }
    return QStringLiteral("r64u \u2014 ") + connectedHostname;
}

void MainWindow::updateWindowTitle()
{
    const QString hostname =
        deviceConnection_->isConnected() ? deviceConnection_->deviceInfo().hostname : QString();
    setWindowTitle(titleFor(hostname));
}

void MainWindow::loadSettings()
{
    QSettings settings;
    const bool autoConnect = settings.value("device/autoConnect", false).toBool();

    if (!savedDevice_.host().isEmpty()) {
        useSavedDevice();

        if (autoConnect) {
            QTimer::singleShot(500, this, &MainWindow::onConnect);
        }
    }

    // Restore window geometry (legitimate UI concern)
    restoreGeometry(settings.value("window/geometry").toByteArray());
    const QByteArray windowState = settings.value("window/state").toByteArray();
    if (!windowState.isEmpty() && !restoreState(windowState, kWindowStateVersion)) {
        qCDebug(LogUi) << "Ignoring saved window state from an older layout; using defaults";
    }

    // Load panel settings
    explorePanel_->loadSettings();
    transferPanel_->loadSettings();
    viewPanel_->loadSettings();
    configPanel_->loadSettings();
}

void MainWindow::saveSettings()
{
    QSettings settings;
    settings.setValue("window/geometry", saveGeometry());
    settings.setValue("window/state", saveState(kWindowStateVersion));

    // Save panel settings
    explorePanel_->saveSettings();
    transferPanel_->saveSettings();
    viewPanel_->saveSettings();
    configPanel_->saveSettings();
}

void MainWindow::useSavedDevice()
{
    const QString host = savedDevice_.host();
    deviceConnection_->setHost(host);
    deviceConnection_->setPassword(savedDevice_.password(host));
}

// Slots

void MainWindow::onPreferences()
{
    if (preferencesDialog_) {
        preferencesDialog_->loadSettings();  // the address may have changed since
    } else {
        preferencesDialog_ = new PreferencesDialog(&savedDevice_, this);
        preferencesDialog_->setDeviceDiscovery(services_->deviceDiscovery());
        preferencesDialog_->setSonglengthsDatabase(metadataBundle_.songlengthsDatabase);
        preferencesDialog_->setHVSCMetadataService(metadataBundle_.hvscMetadataService);
        preferencesDialog_->setGameBase64Service(metadataBundle_.gameBase64Service);
    }

    relocationCoordinator_->setEnabled(false);  // the user is choosing the device here
    if (preferencesDialog_->exec() == QDialog::Accepted) {
        useSavedDevice();
    }
    relocationCoordinator_->setEnabled(true);
}

void MainWindow::onConnect()
{
    if (savedDevice_.host().isEmpty()) {
        QMessageBox::warning(
            this, tr("Connection Error"),
            tr("No host configured. Please set the device address in Preferences."));
        onPreferences();
        return;
    }

    useSavedDevice();
    deviceConnection_->connectToDevice();
}

void MainWindow::onDisconnect()
{
    deviceConnection_->disconnectFromDevice();
}

void MainWindow::onPowerOff()
{
    QMessageBox msgBox(this);
    msgBox.setWindowTitle(tr("Power Off Device"));
    msgBox.setText(tr("Are you sure you want to power off the Ultimate device?\n\n"
                      "You will lose connection and need physical access to turn it back on."));
    msgBox.setIcon(QMessageBox::Warning);
    QPushButton *powerOffButton = msgBox.addButton(tr("Power Off"), QMessageBox::DestructiveRole);
    msgBox.addButton(tr("Cancel"), QMessageBox::RejectRole);
    msgBox.exec();

    if (msgBox.clickedButton() != powerOffButton) {
        return;
    }

    systemCommandController_->powerOff();
    deviceConnection_->disconnectFromDevice();
}

void MainWindow::onRefresh()
{
    if (!deviceConnection_->isConnected()) {
        return;
    }

    // Delegate to the current panel
    switch (currentMode_) {
    case Mode::ExploreRun:
        explorePanel_->refresh();
        break;
    case Mode::Transfer:
        remoteFileModel_->refresh();
        break;
    case Mode::View:
        break;
    case Mode::Config:
        configPanel_->refreshIfEmpty();
        break;
    }

    deviceConnection_->refreshDriveInfo();
}

void MainWindow::onConnectionStateChanged()
{
    DeviceConnectionManager::ConnectionState state = deviceConnection_->state();

    switch (state) {
    case DeviceConnectionManager::ConnectionState::Connecting:
        statusMessageService_->showInfo(tr("Connecting..."));
        break;
    case DeviceConnectionManager::ConnectionState::Connected:
        statusMessageService_->showInfo(tr("Connected"));
        // Navigate to saved directory for the currently active panel only
        if (currentMode_ == Mode::ExploreRun) {
            QString dir = explorePanel_->currentDirectory();
            explorePanel_->setCurrentDirectory(dir.isEmpty() ? "/" : dir);
        } else if (currentMode_ == Mode::Transfer) {
            QString dir = transferPanel_->currentRemoteDir();
            transferPanel_->setCurrentRemoteDir(dir.isEmpty() ? "/" : dir);
        }
        break;
    case DeviceConnectionManager::ConnectionState::Reconnecting:
        statusMessageService_->showWarning(tr("Reconnecting..."));
        break;
    case DeviceConnectionManager::ConnectionState::Disconnected:
        statusMessageService_->showInfo(tr("Disconnected"));
        remoteFileModel_->clear();
        viewPanel_->stopStreamingIfActive();
        break;
    }
}

void MainWindow::onDriveInfoUpdated()
{
    explorePanel_->updateDriveInfo();
}
