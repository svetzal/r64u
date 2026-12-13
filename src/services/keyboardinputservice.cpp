/**
 * @file keyboardinputservice.cpp
 * @brief Implementation of the keyboard input service.
 */

#include "keyboardinputservice.h"

#include "irestclient.h"

#include "utils/logging.h"

#include <QTimer>

#include <utility>

using c64inputcore::InputEvent;

namespace {

hostkeycore::HostKey toHostKey(const QKeyEvent &event)
{
    return {event.key(), event.text(), event.modifiers(), event.nativeScanCode(),
            event.nativeVirtualKey()};
}

QString toHexAddress(quint16 address)
{
    return QStringLiteral("%1").arg(address, 4, 16, QLatin1Char('0'));
}

}  // namespace

KeyboardInputService::KeyboardInputService(IRestClient *restClient, QObject *parent)
    : IErrorEmitter(parent), restClient_(restClient),
      schedule_([this](std::chrono::milliseconds delay, std::function<void()> callback) {
          QTimer::singleShot(delay, Qt::PreciseTimer, this, std::move(callback));
      })
{
    if (!restClient_) {
        return;
    }
    connect(restClient_, &IRestClient::inputEventsSent, this, &KeyboardInputService::onEventsSent);
    connect(restClient_, &IRestClient::inputEventsFailed, this,
            &KeyboardInputService::onEventsFailed);
    connect(restClient_, &IRestClient::inputEventsUnsupported, this,
            &KeyboardInputService::onEventsUnsupported);
}

bool KeyboardInputService::handleKeyPress(QKeyEvent *event)
{
    const hostkeycore::HostKey hostKey = toHostKey(*event);
    const auto stroke = hostkeycore::toC64(hostKey);
    if (!stroke) {
        return false;
    }

    const quint8 petscii = keyToPetscii(event);
    if (restClient_) {
        noticeHostChange();
    }
    if (!restClient_ || support_ == Support::Absent) {
        // Nothing is held down this way, so only the host's auto-repeat repeats a key
        if (petscii == 0) {
            return false;
        }
        sendPetscii(petscii);
        return true;
    }
    if (pressJoystick(*event)) {
        return true;
    }
    if (event->isAutoRepeat()) {
        return true;
    }

    connectionEnded_ = false;
    if (support_ == Support::Unknown && petscii != 0) {
        unconfirmed_.append(static_cast<char>(petscii));
    }
    startAfreshIfUnknown();
    enqueue(tracker_.press(hostkeycore::identify(hostKey), *stroke,
                           event->modifiers().testFlag(Qt::ShiftModifier)));
    return true;
}

bool KeyboardInputService::pressJoystick(const QKeyEvent &event)
{
    if (!joystickPort_) {
        return false;
    }
    const hostkeycore::HostKey hostKey = toHostKey(event);
    const auto input = hostkeycore::toJoystick(hostKey);
    if (!input) {
        return false;
    }
    if (!event.isAutoRepeat()) {
        connectionEnded_ = false;
        startAfreshIfUnknown();
        enqueue(joystickTracker_.press(hostkeycore::identify(hostKey), *input));
    }
    return true;
}

void KeyboardInputService::handleKeyRelease(QKeyEvent *event)
{
    if (event->isAutoRepeat()) {
        return;
    }
    // Whichever of the two knows the key was the one it went down for
    const quint64 hostKey = hostkeycore::identify(toHostKey(*event));
    enqueue(tracker_.release(hostKey));
    enqueue(joystickTracker_.release(hostKey));
}

void KeyboardInputService::setJoystickPort(std::optional<joystickcore::Port> port)
{
    if (restClient_) {
        noticeHostChange();
    }
    if (port && support_ == Support::Absent) {
        giveUpJoystick();
        return;
    }
    if (port != joystickPort_) {
        releaseAll();
        joystickPort_ = port;
    }
}

void KeyboardInputService::giveUpJoystick()
{
    joystickPort_.reset();
    emit errorReported(ErrorCategory::Connection, ErrorSeverity::Warning,
                       tr("Joystick not available"),
                       tr("it needs a Commodore 64 Ultimate or Ultimate 64 with newer firmware. "
                          "All keys type as before."));
    emit joystickUnavailable();
}

void KeyboardInputService::releaseAll()
{
    if (heldKeysUnknown_) {
        forgetInput();
        startAfreshIfUnknown();
        sendNextBatch();
        return;
    }
    pending_ << tracker_.releaseAll();
    enqueue(joystickTracker_.releaseAll());
}

void KeyboardInputService::startAfreshIfUnknown()
{
    if (heldKeysUnknown_) {
        heldKeysUnknown_ = false;
        pending_ << InputEvent{};
    }
}

void KeyboardInputService::forgetInput()
{
    pending_.clear();
    tracker_.clear();
    joystickTracker_.clear();
    joystickMoves_.clear();
}

void KeyboardInputService::endConnection()
{
    connectionEnded_ = true;
    releaseAll();
}

void KeyboardInputService::beginConnection()
{
    support_ = Support::Unknown;
    connectionEnded_ = false;
    failureReported_ = false;
    requestIsOutdated_ = requestInFlight_;
    unconfirmed_.clear();
}

void KeyboardInputService::noticeHostChange()
{
    const QString host = restClient_->host();
    if (host == host_) {
        return;
    }
    host_ = host;
    beginConnection();

    // A request that presses nothing still goes to the device the keys were pressed on
    const bool holdsAnything = !tracker_.isEmpty() || joystickMoves_.holdsAnything();
    forgetInput();
    if (holdsAnything) {
        pending_ << InputEvent{};
    }
    heldKeysUnknown_ = false;
}

void KeyboardInputService::enqueue(const QList<InputEvent> &events)
{
    pending_ << events;
    sendNextBatch();
}

void KeyboardInputService::enqueue(const QList<joystickcore::Move> &moves)
{
    if (joystickPort_) {
        joystickMoves_.add(*joystickPort_, moves);
    }
    sendNextBatch();
}

void KeyboardInputService::sendNextBatch()
{
    if (requestInFlight_) {
        return;
    }
    QList<InputEvent> batch;
    if (gapElapsed_) {
        batch = c64inputcore::takeNextBatch(pending_);
    }
    const bool keysNeedGap = !c64inputcore::changesOnlyModifiers(batch);
    if (c64inputcore::releasesAll(batch)) {
        joystickMoves_.noteReleaseAll();
    }
    // A release of everything concerns the joystick too, so moves must not overtake it
    if (!c64inputcore::releasesAll(pending_)) {
        batch << joystickMoves_.takeNext();
    }
    if (batch.isEmpty()) {
        return;
    }
    requestInFlight_ = true;
    requestIsOutdated_ = false;
    requestPressesKeys_ = c64inputcore::pressesKeys(batch);
    requestNeedsGap_ = keysNeedGap;
    restClient_->sendInputEvents(batch);
}

bool KeyboardInputService::acceptAnswer()
{
    requestInFlight_ = false;
    if (requestNeedsGap_) {
        gapElapsed_ = false;
        schedule_(BatchGap, [this]() {
            gapElapsed_ = true;
            sendNextBatch();
        });
    }
    if (joystickMoves_.hasUnseen()) {
        schedule_(JoystickGap, [this, request = joystickMoves_.latestRequest()]() {
            joystickMoves_.noteSeen(request);
            sendNextBatch();
        });
    }
    if (!requestIsOutdated_) {
        return true;
    }
    sendNextBatch();
    becomeIdle();
    return false;
}

void KeyboardInputService::onEventsSent()
{
    if (!acceptAnswer()) {
        return;
    }
    support_ = Support::Present;
    failureReported_ = false;
    unconfirmed_.clear();
    sendNextBatch();
    becomeIdle();
}

void KeyboardInputService::onEventsFailed(const QString &error)
{
    if (!acceptAnswer()) {
        return;
    }
    qCWarning(LogDevice) << "Key events did not reach the device:" << error;

    // What is waiting builds on key states that may never have come about
    forgetInput();
    unconfirmed_.clear();
    heldKeysUnknown_ = true;

    const bool isFarewell = connectionEnded_ && !requestPressesKeys_;
    if (!failureReported_ && !isFarewell) {
        failureReported_ = true;
        emit errorReported(ErrorCategory::Connection, ErrorSeverity::Warning, tr("Keyboard Error"),
                           tr("Your key presses did not reach the C64: %1").arg(error));
    }
    becomeIdle();
}

void KeyboardInputService::onEventsUnsupported()
{
    if (!acceptAnswer()) {
        return;
    }
    qCInfo(LogDevice) << "The device has no machine:input command;"
                      << "typing through the keyboard buffer instead";
    support_ = Support::Absent;
    forgetInput();
    heldKeysUnknown_ = false;
    typed_ += std::exchange(unconfirmed_, {});
    writeKeyboardBuffer();
    if (joystickPort_) {
        giveUpJoystick();
    }
    becomeIdle();
}

void KeyboardInputService::becomeIdle()
{
    if (isIdle()) {
        emit idle();
    }
}

void KeyboardInputService::sendPetscii(quint8 petscii)
{
    if (!restClient_) {
        qCWarning(LogDevice) << "sendPetscii skipped: REST client not configured";
        emit errorReported(ErrorCategory::FileOperation, ErrorSeverity::Warning, tr("Error"),
                           tr("No REST client configured"));
        return;
    }
    typed_.append(static_cast<char>(petscii));
    writeKeyboardBuffer();
}

void KeyboardInputService::writeKeyboardBuffer()
{
    if (!bufferGapElapsed_ || typed_.isEmpty()) {
        return;
    }
    const QByteArray characters = typed_.left(MaxBufferSize);
    typed_.remove(0, characters.size());

    LOG_VERBOSE() << "KeyboardInputService: Writing PETSCII" << characters.toHex(' ');
    restClient_->writeMem(toHexAddress(KeyboardBufferAddress), characters);
    restClient_->writeMem(toHexAddress(BufferLengthAddress),
                          QByteArray(1, static_cast<char>(characters.size())));

    bufferGapElapsed_ = false;
    schedule_(BufferGap, [this]() {
        bufferGapElapsed_ = true;
        writeKeyboardBuffer();
    });

    for (const char character : characters) {
        emit keySent(static_cast<quint8>(character));
    }
}

void KeyboardInputService::sendText(const QString &text)
{
    for (const QChar &ch : text) {
        char ascii = ch.toLatin1();
        quint8 petscii = asciiToPetscii(ascii);
        if (petscii != 0) {
            sendPetscii(petscii);
        }
    }
}

quint8 KeyboardInputService::keyToPetscii(const QKeyEvent *event)
{
    int key = event->key();
    Qt::KeyboardModifiers mods = event->modifiers();

    // Handle special keys first
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return 13;  // RETURN

    case Qt::Key_Backspace:
        return 20;  // DEL (delete/backspace in PETSCII)

    case Qt::Key_Delete:
        return 20;  // DEL

    case Qt::Key_Home:
        if (mods & Qt::ShiftModifier) {
            return 147;  // CLR (clear screen)
        }
        return 19;  // HOME

    case Qt::Key_Up:
        return 145;  // Cursor up

    case Qt::Key_Down:
        return 17;  // Cursor down

    case Qt::Key_Left:
        return 157;  // Cursor left

    case Qt::Key_Right:
        return 29;  // Cursor right

    case Qt::Key_F1:
        return 133;  // F1

    case Qt::Key_F2:
        return 137;  // F2

    case Qt::Key_F3:
        return 134;  // F3

    case Qt::Key_F4:
        return 138;  // F4

    case Qt::Key_F5:
        return 135;  // F5

    case Qt::Key_F6:
        return 139;  // F6

    case Qt::Key_F7:
        return 136;  // F7

    case Qt::Key_F8:
        return 140;  // F8

    case Qt::Key_Escape:
        return 3;  // RUN/STOP (may not work remotely)

    case Qt::Key_Insert:
        return 148;  // INSERT

    default:
        break;
    }

    // For regular characters, use the text from the event
    QString text = event->text();
    if (!text.isEmpty()) {
        char ascii = text.at(0).toLatin1();
        return asciiToPetscii(ascii);
    }

    return 0;  // Key not handled
}

quint8 KeyboardInputService::asciiToPetscii(char ascii)
{
    // Space
    if (ascii == ' ') {
        return 32;
    }

    // Numbers 0-9 (same in ASCII and PETSCII)
    if (ascii >= '0' && ascii <= '9') {
        return static_cast<quint8>(ascii);
    }

    // Uppercase letters A-Z (same in ASCII and PETSCII)
    if (ascii >= 'A' && ascii <= 'Z') {
        return static_cast<quint8>(ascii);
    }

    // Lowercase letters a-z -> convert to uppercase for BASIC
    if (ascii >= 'a' && ascii <= 'z') {
        return static_cast<quint8>(ascii - 32);  // Convert to uppercase
    }

    // Common punctuation (mostly same as ASCII)
    switch (ascii) {
    case '!':
        return 33;
    case '"':
        return 34;
    case '#':
        return 35;
    case '$':
        return 36;
    case '%':
        return 37;
    case '&':
        return 38;
    case '\'':
        return 39;
    case '(':
        return 40;
    case ')':
        return 41;
    case '*':
        return 42;
    case '+':
        return 43;
    case ',':
        return 44;
    case '-':
        return 45;
    case '.':
        return 46;
    case '/':
        return 47;
    case ':':
        return 58;
    case ';':
        return 59;
    case '<':
        return 60;
    case '=':
        return 61;
    case '>':
        return 62;
    case '?':
        return 63;
    case '@':
        return 64;
    case '[':
        return 91;
    case '\\':
    case static_cast<char>(0xA3):  // Pound sign in Latin-1
        return 92;
    case ']':
        return 93;
    case '^':
        return 94;  // Up arrow in PETSCII
    case '_':
        return 95;  // Left arrow in PETSCII
    default:
        break;
    }

    return 0;  // Character not supported
}
