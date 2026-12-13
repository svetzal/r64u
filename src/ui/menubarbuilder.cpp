#include "menubarbuilder.h"

#include "systemcommandcontroller.h"
#include "version.h"

#include <QKeySequence>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QTabWidget>

QAction *menubar::Builder::build(QMainWindow *window, SystemCommandController *sysCtrl,
                                 QTabWidget *modeTabWidget, QAction *fullScreenAction)
{
    // File menu
    auto *fileMenu = window->menuBar()->addMenu(QObject::tr("&File"));

    auto *connectAction = fileMenu->addAction(QObject::tr("&Connect"));
    QObject::connect(connectAction, &QAction::triggered, window,
                     [window]() { QMetaObject::invokeMethod(window, "onConnect"); });

    auto *disconnectAction = fileMenu->addAction(QObject::tr("&Disconnect"));
    QObject::connect(disconnectAction, &QAction::triggered, window,
                     [window]() { QMetaObject::invokeMethod(window, "onDisconnect"); });

    fileMenu->addSeparator();

    auto *prefsAction = fileMenu->addAction(QObject::tr("&Preferences..."));
    prefsAction->setShortcut(QKeySequence::Preferences);
    prefsAction->setMenuRole(QAction::PreferencesRole);
    QObject::connect(prefsAction, &QAction::triggered, window,
                     [window]() { QMetaObject::invokeMethod(window, "onPreferences"); });

    fileMenu->addSeparator();

    auto *quitAction = fileMenu->addAction(QObject::tr("&Quit"));
    quitAction->setShortcut(QKeySequence::Quit);
    quitAction->setMenuRole(QAction::QuitRole);
    QObject::connect(quitAction, &QAction::triggered, window, &QMainWindow::close);

    // View menu
    auto *viewMenu = window->menuBar()->addMenu(QObject::tr("&View"));

    auto *exploreAction = viewMenu->addAction(QObject::tr("&Explore/Run Mode"));
    exploreAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    QObject::connect(exploreAction, &QAction::triggered, modeTabWidget,
                     [modeTabWidget]() { modeTabWidget->setCurrentIndex(0); });

    auto *transferAction = viewMenu->addAction(QObject::tr("&Transfer Mode"));
    transferAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_2));
    QObject::connect(transferAction, &QAction::triggered, modeTabWidget,
                     [modeTabWidget]() { modeTabWidget->setCurrentIndex(1); });

    auto *viewModeAction = viewMenu->addAction(QObject::tr("&View Mode"));
    viewModeAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_3));
    QObject::connect(viewModeAction, &QAction::triggered, modeTabWidget,
                     [modeTabWidget]() { modeTabWidget->setCurrentIndex(2); });

    auto *configModeAction = viewMenu->addAction(QObject::tr("&Config Mode"));
    configModeAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_4));
    QObject::connect(configModeAction, &QAction::triggered, modeTabWidget,
                     [modeTabWidget]() { modeTabWidget->setCurrentIndex(3); });

    if (fullScreenAction) {
        viewMenu->addSeparator();
        viewMenu->addAction(fullScreenAction);
    }

    viewMenu->addSeparator();

    auto *refreshAction = viewMenu->addAction(QObject::tr("&Refresh"));
    refreshAction->setShortcut(QKeySequence::Refresh);
    QObject::connect(refreshAction, &QAction::triggered, window,
                     [window]() { QMetaObject::invokeMethod(window, "onRefresh"); });

    // Machine menu
    auto *machineMenu = window->menuBar()->addMenu(QObject::tr("&Machine"));

    auto *resetMachineAction = machineMenu->addAction(QObject::tr("&Reset"));
    QObject::connect(resetMachineAction, &QAction::triggered, sysCtrl,
                     &SystemCommandController::onReset);

    machineMenu->addSeparator();

    auto *ejectDriveAAction = machineMenu->addAction(QObject::tr("Eject Drive &A"));
    QObject::connect(ejectDriveAAction, &QAction::triggered, sysCtrl,
                     &SystemCommandController::onEjectDriveA);

    auto *ejectDriveBAction = machineMenu->addAction(QObject::tr("Eject Drive &B"));
    QObject::connect(ejectDriveBAction, &QAction::triggered, sysCtrl,
                     &SystemCommandController::onEjectDriveB);

    // Help menu
    auto *helpMenu = window->menuBar()->addMenu(QObject::tr("&Help"));

    auto *aboutAction = helpMenu->addAction(QObject::tr("&About r64u"));
    aboutAction->setMenuRole(QAction::AboutRole);
    QObject::connect(aboutAction, &QAction::triggered, window, [window]() {
        QMessageBox::about(window, QObject::tr("About r64u"),
                           QObject::tr("<h3>r64u</h3>"
                                       "<p>Version %1</p>"
                                       "<p>Remote access tool for Commodore 64 Ultimate "
                                       "devices.</p>")
                               .arg(QStringLiteral(R64U_VERSION)));
    });

    // Left to itself, Qt on macOS moves items into the app menu by what their text looks
    // like, and "Config Mode" looks like settings
    for (const QAction *menuTitle : window->menuBar()->actions()) {
        for (QAction *action : menuTitle->menu()->actions()) {
            if (action->menuRole() == QAction::TextHeuristicRole) {
                action->setMenuRole(QAction::NoRole);
            }
        }
    }

    return refreshAction;
}
