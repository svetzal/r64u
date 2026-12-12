#ifndef FAKESTREAMCONTROLPORT_H
#define FAKESTREAMCONTROLPORT_H

#include <QByteArray>
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>

/**
 * @brief Stands in for a device's TCP stream control port.
 *
 * Listens on an ephemeral localhost port, accepts every connection and
 * collects all bytes clients send, in arrival order. Like the real device it
 * answers nothing except an authenticate command, as set by setPasswordAnswer().
 */
class FakeStreamControlPort : public QObject
{
public:
    /// What the device does when a client presents a password.
    enum class PasswordAnswer {
        None,    ///< Says nothing; answerPassword() can answer later
        Accept,  ///< Answers 1 and keeps the connection
        Reject,  ///< Answers 0 and closes the connection
        Close    ///< Closes the connection without answering
    };

    explicit FakeStreamControlPort(QObject *parent = nullptr) : QObject(parent)
    {
        server_.listen(QHostAddress::LocalHost, 0);
        connect(&server_, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *socket = server_.nextPendingConnection()) {
                ++connectionCount_;
                client_ = socket;
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                    const QByteArray data = socket->readAll();
                    received_ += data;
                    if (data.startsWith(QByteArrayLiteral("\x1F\xFF"))) {
                        answer(socket);
                    }
                });
                connect(socket, &QTcpSocket::disconnected, this,
                        [this, socket]() { received_ += socket->readAll(); });
            }
        });
    }

    [[nodiscard]] bool isListening() const { return server_.isListening(); }
    [[nodiscard]] quint16 port() const { return server_.serverPort(); }
    [[nodiscard]] QByteArray received() const { return received_; }
    [[nodiscard]] int connectionCount() const { return connectionCount_; }

    void setPasswordAnswer(PasswordAnswer answer) { passwordAnswer_ = answer; }

    /// Accepts the password on the latest connection, after PasswordAnswer::None.
    void acceptPassword()
    {
        if (client_) {
            client_->write(QByteArray(1, '\x01'));
        }
    }

private:
    void answer(QTcpSocket *socket)
    {
        switch (passwordAnswer_) {
        case PasswordAnswer::None:
            break;
        case PasswordAnswer::Accept:
            socket->write(QByteArray(1, '\x01'));
            break;
        case PasswordAnswer::Reject:
            socket->write(QByteArray(1, '\x00'));
            socket->disconnectFromHost();
            break;
        case PasswordAnswer::Close:
            socket->disconnectFromHost();
            break;
        }
    }

    QTcpServer server_;
    QByteArray received_;
    QPointer<QTcpSocket> client_;
    int connectionCount_ = 0;
    PasswordAnswer passwordAnswer_ = PasswordAnswer::None;
};

#endif  // FAKESTREAMCONTROLPORT_H
