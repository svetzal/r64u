#ifndef VIEWPANEL_H
#define VIEWPANEL_H

#include "core/joystickcore.h"
#include "core/playbackcore.h"
#include "ui/ipanel.h"

#include <QButtonGroup>
#include <QLabel>
#include <QRadioButton>
#include <QToolBar>
#include <QWidget>

#include <optional>

class QAction;
class QActionGroup;
class QEvent;

class DeviceConnectionManager;
class ErrorHandler;
class VideoDisplayWidget;
class StreamingService;
class VideoRecordingService;
class ScreenshotService;
class StreamingDiagnosticsWidget;
struct DiagnosticsSnapshot;

class ViewPanel : public QWidget, public IPanel
{
    Q_OBJECT

public:
    QObject *asQObject() override { return this; }

    explicit ViewPanel(DeviceConnectionManager *connection, ErrorHandler *errorHandler,
                       QWidget *parent = nullptr);
    ~ViewPanel() override;

    // Public API for MainWindow coordination
    void stopStreamingIfActive();

    /**
     * @brief Returns the streaming service for external control.
     * @return Pointer to the streaming service.
     */
    [[nodiscard]] StreamingService *streamingService() const { return streamingService_; }

    /**
     * @brief Injects the streaming service. Wires all streaming-related connections.
     * @param manager Must be alive when this ViewPanel's destructor starts; it may be a
     *        child of this panel (the panel stops listening to it before children die).
     */
    void setStreamingService(StreamingService *manager);

    /**
     * @brief Returns the recording service.
     * @return Pointer to the recording service.
     */
    [[nodiscard]] VideoRecordingService *recordingService() const { return recordingService_; }

    /**
     * @brief Injects the video recording service. Wires recording-related connections.
     * @param service Must be alive when this ViewPanel's destructor starts; it may be a
     *        child of this panel (the panel stops listening to it before children die).
     */
    void setRecordingService(VideoRecordingService *service);

    /**
     * @brief Injects the screenshot service.
     * @param service Owned by the caller; must outlive this ViewPanel.
     */
    void setScreenshotService(ScreenshotService *service);

    // Settings
    void loadSettings();
    void saveSettings();
    [[nodiscard]] int scalingMode() const;
    [[nodiscard]] playbackcore::Mode playbackMode() const { return playbackMode_; }

    /**
     * @brief Hides (or restores) the panel's own chrome so the video can fill a screen.
     * @param hidden true to hide the toolbar.
     */
    void setChromeHidden(bool hidden);

    /**
     * @brief Adds the window's full-screen action to this panel's toolbar.
     * @param action Owned by the caller; must outlive this panel.
     */
    void setFullScreenAction(QAction *action);

    /**
     * @brief Gives keyboard focus to the video display so key presses reach the C64.
     */
    void focusVideoDisplay();

signals:
    void statusMessage(const QString &message, int timeout = 0);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onConnectionStateChanged();
    void onStartStreaming();
    void onStopStreaming();
    void onVideoFormatDetected(int format);
    void onStreamingStarted();
    void onStreamingStopped();
    void onStreamUnavailable(const QString &explanation);
    void onScalingModeChanged(int id);
    void onLowLatencyToggled(bool checked);
    void onJoystickPortChosen(QAction *portAction);
    void onCaptureScreenshot();
    void onStartRecording();
    void onStopRecording();
    void onRecordingStarted(const QString &filePath);
    void onRecordingStopped(const QString &filePath, int frameCount);
    void onRecordingError(const QString &error);
    void onStatsToggled(bool checked);
    void onDiagnosticsUpdated(const DiagnosticsSnapshot &snapshot);
    void onStatsExpandedChanged();
    void onKeyboardFocusChanged(bool focused);

private:
    /// What the placeholder screen says while there are no frames to show.
    enum class StreamState { Idle, Starting, Unavailable };

    void setupUi();
    void setupJoystickAction();
    void setupStatsOverlay();
    void setupConnections();
    void disconnectFromServices();
    void updateActions();

    /// Delays picture and sound alike, as @p mode says.
    void applyPlaybackMode(playbackcore::Mode mode);

    /// Returns the port whose joystick the keys work, or nothing if they all type.
    [[nodiscard]] std::optional<joystickcore::Port> activeJoystick() const;

    /// Selects the port that the joystick is in while it is on.
    void selectJoystickPort(joystickcore::Port port);

    /// Has the keys do what the Joystick button and its menu say.
    void applyJoystick();
    void updatePlaceholder();
    void setStreamStatusText(const QString &text);
    void refreshStreamStatusLabel();
    void positionStatsOverlay();

    // Dependencies (not owned)
    DeviceConnectionManager *deviceConnection_ = nullptr;
    ErrorHandler *errorHandler_;

    // Injected services (not owned)
    StreamingService *streamingService_ = nullptr;
    VideoRecordingService *recordingService_ = nullptr;
    ScreenshotService *screenshotService_ = nullptr;

    // UI widgets
    QToolBar *toolBar_ = nullptr;
    VideoDisplayWidget *videoDisplayWidget_ = nullptr;
    QAction *startStreamAction_ = nullptr;
    QAction *stopStreamAction_ = nullptr;
    QAction *captureScreenshotAction_ = nullptr;
    QAction *startRecordingAction_ = nullptr;
    QAction *stopRecordingAction_ = nullptr;
    QLabel *streamStatusLabel_ = nullptr;
    QButtonGroup *scalingModeGroup_ = nullptr;
    QRadioButton *sharpRadio_ = nullptr;
    QRadioButton *smoothRadio_ = nullptr;
    QRadioButton *integerRadio_ = nullptr;
    QAction *statsAction_ = nullptr;
    QAction *lowLatencyAction_ = nullptr;
    QAction *joystickAction_ = nullptr;
    QActionGroup *joystickPortGroup_ = nullptr;  ///< Each action's data is a port number
    QAction *statusSeparator_ = nullptr;
    StreamingDiagnosticsWidget *diagnosticsWidget_ = nullptr;

    // Display state
    playbackcore::Mode playbackMode_ = playbackcore::Mode::Smooth;
    joystickcore::Port joystickPort_ = joystickcore::DefaultPort;
    QString streamStatusText_;
    bool keyboardFocused_ = false;
    StreamState streamState_ = StreamState::Idle;
    QString unavailableExplanation_;  ///< Shown while streamState_ is Unavailable
};

#endif  // VIEWPANEL_H
