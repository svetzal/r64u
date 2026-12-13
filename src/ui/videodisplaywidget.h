#ifndef VIDEODISPLAYWIDGET_H
#define VIDEODISPLAYWIDGET_H

#include "core/joystickcore.h"
#include "core/playbackcore.h"
#include "core/videoframeplayout.h"
#include "services/videostreamreceiverservice.h"

#include <QElapsedTimer>
#include <QImage>
#include <QRgb>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class QPainter;

#include <functional>
#include <optional>

/**
 * @brief Widget for rendering VIC-II video frames.
 *
 * This widget converts 4-bit VIC-II color indexed frames to RGB and
 * displays them scaled to fit the widget while maintaining aspect ratio.
 *
 * The widget supports both PAL (384x272) and NTSC (384x240) formats and
 * can switch between them dynamically based on detected video format.
 *
 * Depending on the playback mode, frames appear as they arrive or at the steady
 * rate of the C64 a moment later, in step with the sound.
 *
 * @par Example usage:
 * @code
 * VideoDisplayWidget *display = new VideoDisplayWidget(this);
 *
 * // Connect to video receiver
 * connect(receiver, &VideoStreamReceiverService::frameReady,
 *         display, &VideoDisplayWidget::displayFrame);
 * @endcode
 */
class VideoDisplayWidget : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Video scaling mode for upscaling the display.
     */
    enum class ScalingMode {
        Sharp,   ///< Nearest-neighbor (no interpolation) - crisp pixels
        Smooth,  ///< Bilinear interpolation - smooth but fuzzy
        Integer  ///< Integer scaling with letterboxing - pixel-perfect
    };
    Q_ENUM(ScalingMode)

    /// Frame width in pixels
    static constexpr int FrameWidth = 384;

    /// PAL frame height
    static constexpr int PalHeight = 272;

    /// NTSC frame height
    static constexpr int NtscHeight = 240;

    /// Bytes per line (384 pixels at 4 bits = 192 bytes)
    static constexpr int BytesPerLine = 192;

    /**
     * @brief Constructs a video display widget.
     * @param parent Optional parent widget.
     */
    explicit VideoDisplayWidget(QWidget *parent = nullptr);

    /**
     * @brief Destructor.
     */
    ~VideoDisplayWidget() override;

    /**
     * @brief Returns the format of the latest frame on display.
     * @return The video format (PAL, NTSC, or Unknown).
     */
    [[nodiscard]] VideoStreamReceiverService::VideoFormat videoFormat() const
    {
        return videoFormat_;
    }

    /**
     * @brief Returns the current scaling mode.
     * @return The scaling mode.
     */
    [[nodiscard]] ScalingMode scalingMode() const { return scalingMode_; }

    /**
     * @brief Returns the current displayed frame as a QImage.
     * @return The current frame, or a null QImage if no frame is being displayed.
     */
    [[nodiscard]] QImage currentFrame() const;

    /**
     * @brief Sets the scaling mode.
     * @param mode The scaling mode to use.
     */
    void setScalingMode(ScalingMode mode);

    /**
     * @brief Sets how long to hold frames back to hide pauses in the network.
     * @param mode Takes effect at once, also while frames are arriving.
     */
    void setPlaybackMode(playbackcore::Mode mode);

    /**
     * @brief Returns the frames waiting to be shown and the stutters since clear().
     */
    [[nodiscard]] videostream::FramePlayout::Stats playoutStats() const { return playout_.stats(); }

    /**
     * @brief Replaces the clock that times the frames, so that tests can simulate time.
     * @param clockMs Returns steady time in milliseconds.
     */
    void setClock(std::function<double()> clockMs) { clockMs_ = std::move(clockMs); }

    /**
     * @brief Sets the lines shown on the C64 screen painted while no frame is available.
     * @param lines Screen lines, one per row, in the C64's uppercase set.
     */
    void setPlaceholderLines(const QStringList &lines);

    /**
     * @brief Returns the lines shown while no frame is available.
     */
    [[nodiscard]] const QStringList &placeholderLines() const { return placeholderLines_; }

    /**
     * @brief Sets what the badge over the video says that the keys do.
     * @param port The port whose joystick they work, or nothing if they all type.
     */
    void setJoystickPort(std::optional<joystickcore::Port> port);

    /**
     * @brief Returns what the badge over the video says now.
     */
    [[nodiscard]] QString keyboardBadge() const;

    /**
     * @brief Returns the recommended size for the widget.
     * @return The size hint based on current video format.
     */
    [[nodiscard]] QSize sizeHint() const override;

    /**
     * @brief Returns the minimum size for the widget.
     * @return The minimum size (quarter of native resolution).
     */
    [[nodiscard]] QSize minimumSizeHint() const override;

public slots:
    /**
     * @brief Accepts a video frame that just arrived, to show it when it is due.
     * @param frameData Raw 4-bit indexed color data (packed, 2 pixels per byte).
     * @param frameNumber The frame sequence number.
     * @param format The video format (PAL or NTSC).
     */
    void displayFrame(const QByteArray &frameData, quint16 frameNumber,
                      VideoStreamReceiverService::VideoFormat format);

    /**
     * @brief Clears the display to black and forgets the frames still waiting.
     */
    void clear();

signals:
    /**
     * @brief Emitted when the format of the displayed video changes.
     * @param format The new video format.
     */
    void formatChanged(VideoStreamReceiverService::VideoFormat format);

    /**
     * @brief Emitted when a key is pressed while the widget has focus.
     * @param event The key event.
     */
    void keyPressed(QKeyEvent *event);

    /**
     * @brief Emitted when a key is released while the widget has focus.
     *
     * The key-down may have gone elsewhere, for instance to a shortcut.
     * @param event The key event.
     */
    void keyReleased(QKeyEvent *event);

    /**
     * @brief Emitted when keys held down now may be released without keyReleased().
     *
     * That is the case once the widget loses focus or is hidden.
     */
    void keysAbandoned();

    /**
     * @brief Emitted when the scaling mode changes.
     * @param mode The new scaling mode.
     */
    void scalingModeChanged(ScalingMode mode);

    /**
     * @brief Emitted when the widget gains or loses keyboard focus.
     * @param focused true while key presses go to the C64.
     */
    void keyboardFocusChanged(bool focused);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    [[nodiscard]] QRect calculateDisplayRect() const;
    void paintKeyboardIndicator(QPainter &painter) const;
    /// Shows the latest frame that is due, and wakes up again for the next one.
    void showDueFrame();

    // Display state
    QImage displayImage_;
    VideoStreamReceiverService::VideoFormat videoFormat_ =
        VideoStreamReceiverService::VideoFormat::Unknown;
    ScalingMode scalingMode_ = ScalingMode::Integer;
    bool hasFrame_ = false;
    QStringList placeholderLines_;
    std::optional<joystickcore::Port> joystickPort_;

    // Timing of frames
    videostream::FramePlayout playout_;
    QTimer *displayTimer_ = nullptr;
    QElapsedTimer uptime_;
    std::function<double()> clockMs_;
};

#endif  // VIDEODISPLAYWIDGET_H
