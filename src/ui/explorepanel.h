#ifndef EXPLOREPANEL_H
#define EXPLOREPANEL_H

#include "core/filetypecore.h"
#include "services/explorepanelservices.h"
#include "services/metadataservicebundle.h"
#include "ui/ipanel.h"

#include <QSplitter>
#include <QToolBar>
#include <QTreeView>
#include <QWidget>

class DeviceConnectionManager;
class ErrorHandler;
class RemoteFileModel;
class StreamingService;
class FileDetailsPanel;
class PathNavigationWidget;
class DriveStatusWidget;
class PlaylistWidget;
class FileActionController;
class ExploreFavoritesController;
class ExploreContextMenuController;
class ExploreNavigationController;
class NavigationViewAdapter;
class PreviewCoordinator;
class QMenu;

class ExplorePanel : public QWidget, public IPanel
{
    Q_OBJECT

public:
    QObject *asQObject() override { return this; }

    explicit ExplorePanel(DeviceConnectionManager *connection, RemoteFileModel *model,
                          const ExplorePanelServices &services, ErrorHandler *errorHandler,
                          QWidget *parent = nullptr);

    // Public API for MainWindow coordination
    void setCurrentDirectory(const QString &path) override;
    QString currentDirectory() const override;
    void refresh();
    void refreshIfStale();
    void updateDriveInfo();

    // Settings
    void loadSettings();
    void saveSettings();

    // Metadata services injection (bundled)
    void setMetadataServices(const MetadataServiceBundle &bundle);

    // Streaming service injection (for auto-start on play/run)
    void setStreamingService(StreamingService *manager);

    // Selection info for MainWindow
    QString selectedPath() const;
    bool isSelectedDirectory() const;

signals:
    void statusMessage(const QString &message, int timeout = 0);
    void selectionChanged();
    void ejectDriveARequested();
    void ejectDriveBRequested();

private slots:
    void onConnectionStateChanged();
    void onSelectionChanged();
    void onDoubleClicked(const QModelIndex &index);
    void onContextMenu(const QPoint &pos);
    void onParentFolder();
    /// Hands the playlist's space to the details screen, or gives it back.
    void onPlaylistCollapsedChanged(bool collapsed);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    /// Notices when the window that holds this panel is minimized or restored.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setupUi();
    void setupConnections();
    /// Follows the drives for changes made elsewhere only while the user can see them.
    void updateDriveWatch();

    // Dependencies (not owned)
    DeviceConnectionManager *deviceConnection_ = nullptr;
    RemoteFileModel *remoteFileModel_ = nullptr;
    PlaylistService *playlistService_ = nullptr;

    // Owned controllers (Qt parent ownership)
    FileActionController *actionController_ = nullptr;
    ExploreFavoritesController *favoritesController_ = nullptr;
    ExploreContextMenuController *contextMenu_ = nullptr;
    NavigationViewAdapter *navViewAdapter_ = nullptr;
    ExploreNavigationController *navController_ = nullptr;
    PreviewCoordinator *previewCoordinator_ = nullptr;

    // UI widgets
    QSplitter *splitter_ = nullptr;
    QSplitter *rightSplitter_ = nullptr;
    QTreeView *treeView_ = nullptr;
    FileDetailsPanel *fileDetailsPanel_ = nullptr;
    PlaylistWidget *playlistWidget_ = nullptr;
    QToolBar *toolBar_ = nullptr;
    PathNavigationWidget *navWidget_ = nullptr;
    DriveStatusWidget *drive8Status_ = nullptr;
    DriveStatusWidget *drive9Status_ = nullptr;

    // Toolbar actions
    QAction *playAction_ = nullptr;
    QAction *runAction_ = nullptr;
    QAction *mountAction_ = nullptr;
    QAction *refreshAction_ = nullptr;
    QAction *toggleFavoriteAction_ = nullptr;
    QMenu *favoritesMenu_ = nullptr;

    /// The playlist's height before it was folded away, restored when it reopens
    int expandedPlaylistHeight_ = 150;
};

#endif  // EXPLOREPANEL_H
