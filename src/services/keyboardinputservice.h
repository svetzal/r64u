#ifndef KEYBOARDINPUTSERVICE_H
#define KEYBOARDINPUTSERVICE_H

#include "ierroremitter.h"

#include "core/c64inputcore.h"
#include "core/hostkeycore.h"
#include "core/joystickcore.h"

#include <QByteArray>
#include <QKeyEvent>
#include <QList>
#include <QString>

#include <chrono>
#include <functional>
#include <optional>

class IRestClient;

/**
 * @brief Lets the keyboard of this computer stand in for the C64's own, and for a joystick.
 *
 * Host keys going down and up become C64 keys going down and up, through the device's
 * `machine:input` command. Anything that reads the C64 keyboard sees them, games included,
 * and the C64 repeats held keys by itself.
 *
 * Requests go one at a time, because only then do they arrive in order, and far enough
 * apart for the C64 to look at its keyboard in between.
 *
 * On request the cursor keys and Space work a joystick instead, while the other keys still
 * type. Joystick moves share the requests of the keys, but do not wait for their pace.
 *
 * Firmware without that command, and cartridges, get typed characters in the KERNAL's
 * keyboard buffer instead, at $0277 with its length at $C6. That works for BASIC and other
 * programs that read the keyboard through the KERNAL, but holds no keys down. There is no
 * such substitute for a joystick.
 */
class KeyboardInputService : public IErrorEmitter
{
    Q_OBJECT

public:
    /// Calls a function once, after a delay.
    using Scheduler =
        std::function<void(std::chrono::milliseconds delay, std::function<void()> callback)>;

    /// C64 keyboard buffer address
    static constexpr quint16 KeyboardBufferAddress = 0x0277;

    /// C64 keyboard buffer length address
    static constexpr quint16 BufferLengthAddress = 0x00C6;

    /// Maximum characters in keyboard buffer
    static constexpr int MaxBufferSize = 10;

    /// Time between an answer and the next request. Counting from the answer keeps a request that
    /// arrived late from being overtaken by the next before the C64 has read its keys, which it
    /// does once per video frame (20 ms).
    static constexpr std::chrono::milliseconds BatchGap{30};

    /// Time from the answer to a joystick move until the same part of the stick moves again, so
    /// that a game which looks once per video frame (20 ms) sees both
    static constexpr std::chrono::milliseconds JoystickGap{20};

    /// Time for the C64 to take characters out of its keyboard buffer before it is written again
    static constexpr std::chrono::milliseconds BufferGap{100};

    /**
     * @brief Constructs the keyboard input service.
     * @param restClient REST client for sending commands.
     * @param parent Optional parent QObject.
     */
    explicit KeyboardInputService(IRestClient *restClient, QObject *parent = nullptr);

    /**
     * @brief Replaces the timer that spaces out requests, so that tests can simulate time.
     */
    void setScheduler(Scheduler scheduler) { schedule_ = std::move(scheduler); }

    /**
     * @brief Handles a Qt key press event.
     * @param event The key event to process.
     * @return True if the key is one for the C64, false otherwise.
     */
    bool handleKeyPress(QKeyEvent *event);

    /**
     * @brief Handles a Qt key release event, letting go of what the key pressed.
     * @param event The key event to process.
     */
    void handleKeyRelease(QKeyEvent *event);

    /**
     * @brief Chooses what the cursor keys and Space do from here on.
     *
     * Lets go of everything that is held first. On a device known to lack the command, the
     * keys keep typing, the reason is reported and joystickUnavailable() is emitted.
     * @param port The port whose joystick they work, or nothing to have them type.
     */
    void setJoystickPort(std::optional<joystickcore::Port> port);

    /**
     * @brief Returns the port whose joystick the cursor keys and Space work, if any.
     */
    [[nodiscard]] std::optional<joystickcore::Port> joystickPort() const { return joystickPort_; }

    /**
     * @brief Lets go of every key held on the C64, and of the joystick.
     *
     * Call it whenever key releases may go unseen from here on. Keys typed before are
     * still delivered first.
     */
    void releaseAll();

    /**
     * @brief Releases everything because the device is going away.
     *
     * Should it be gone already, the user is not told about the keys as well.
     */
    void endConnection();

    /**
     * @brief Finds out anew what the device can do, as it may have newer firmware now.
     */
    void beginConnection();

    /**
     * @brief Returns whether every key event has reached the device or been given up.
     */
    [[nodiscard]] bool isIdle() const
    {
        return !requestInFlight_ && pending_.isEmpty() && joystickMoves_.isEmpty();
    }

    /**
     * @brief Puts a single PETSCII character in the C64's keyboard buffer.
     *
     * Characters that follow closely wait, and then go together.
     * @param petscii The PETSCII code to send.
     */
    void sendPetscii(quint8 petscii);

    /**
     * @brief Puts a string of text in the C64's keyboard buffer.
     * @param text ASCII text to convert and send.
     */
    void sendText(const QString &text);

signals:
    /**
     * @brief Emitted when a character was written to the C64's keyboard buffer.
     * @param petscii The PETSCII code that was sent.
     */
    void keySent(quint8 petscii);

    /**
     * @brief Emitted when isIdle() becomes true.
     */
    void idle();

    /**
     * @brief Emitted when the device turns out to take no joystick input, so that all keys
     *        type again. The user was told already.
     */
    void joystickUnavailable();

private:
    /// Whether the device has the `machine:input` command.
    enum class Support { Unknown, Present, Absent };

    void onEventsSent();
    void onEventsFailed(const QString &error);
    void onEventsUnsupported();

    /// Ends the wait for an answer. Returns false if it is about an earlier connection.
    bool acceptAnswer();

    void noticeHostChange();

    /// Passes a key on to the joystick. Returns false if the key is for typing.
    bool pressJoystick(const QKeyEvent &event);

    /// Tells the user that there is no joystick, and has all keys type.
    void giveUpJoystick();

    /// Has the device let go of everything before the next press, if it may hold anything.
    void startAfreshIfUnknown();

    /// Forgets what is held and what is waiting to be sent.
    void forgetInput();

    void enqueue(const QList<c64inputcore::InputEvent> &events);
    void enqueue(const QList<joystickcore::Move> &moves);
    void sendNextBatch();
    void becomeIdle();
    void writeKeyboardBuffer();

    /**
     * @brief Converts a Qt key event to PETSCII code.
     * @param event The key event.
     * @return PETSCII code, or 0 if the key cannot be mapped.
     */
    [[nodiscard]] static quint8 keyToPetscii(const QKeyEvent *event);

    /**
     * @brief Converts an ASCII character to PETSCII.
     * @param ascii The ASCII character.
     * @return PETSCII code.
     */
    [[nodiscard]] static quint8 asciiToPetscii(char ascii);

    IRestClient *restClient_;
    Scheduler schedule_;

    // The connection
    QString host_;
    Support support_ = Support::Unknown;
    bool connectionEnded_ = false;

    // Keys going to the device
    c64inputcore::KeyTracker tracker_;
    QList<c64inputcore::InputEvent> pending_;
    std::optional<joystickcore::Port> joystickPort_;
    joystickcore::KeyTracker joystickTracker_;  ///< Empty while there is no joystickPort_
    joystickcore::MoveQueue joystickMoves_;
    bool requestInFlight_ = false;
    bool requestIsOutdated_ = false;   ///< Its answer says nothing about this connection
    bool requestNeedsGap_ = false;     ///< The C64 must notice its keys before the next ones
    bool requestPressesKeys_ = false;  ///< Rather than only releasing some
    bool gapElapsed_ = true;           ///< Since the latest answer about keys
    bool heldKeysUnknown_ = false;     ///< A request failed, so the device may hold any key
    bool failureReported_ = false;     ///< Since the latest request that succeeded

    // Characters going to the keyboard buffer
    QByteArray unconfirmed_;  ///< Typed while support_ is Unknown, in case it turns out Absent
    QByteArray typed_;        ///< Waiting to be written
    bool bufferGapElapsed_ = true;
};

#endif  // KEYBOARDINPUTSERVICE_H
