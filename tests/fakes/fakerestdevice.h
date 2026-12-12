#ifndef FAKERESTDEVICE_H
#define FAKERESTDEVICE_H

#include <QByteArray>
#include <QByteArrayList>
#include <QHostAddress>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

/**
 * @brief Stands in for a device's REST API on an ephemeral localhost port.
 *
 * Records each request's head and gives every request the same canned answer.
 */
class FakeRestDevice : public QObject
{
public:
    explicit FakeRestDevice(QObject *parent = nullptr) : QObject(parent)
    {
        server_.listen(QHostAddress::LocalHost, 0);
        connect(&server_, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *socket = server_.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { answer(socket); });
            }
        });
    }

    [[nodiscard]] QString url() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort());
    }

    void setAnswer(const QByteArray &status, const QByteArray &body)
    {
        status_ = status;
        body_ = body;
    }

    /// The request lines received, e.g. "PUT /v1/streams/video:stop HTTP/1.1".
    [[nodiscard]] QByteArrayList requestLines() const { return requestLines_; }
    [[nodiscard]] QByteArray lastHead() const { return lastHead_; }

private:
    void answer(QTcpSocket *socket)
    {
        // Every request this serves has an empty body, so the head is the whole request
        const QByteArray head = socket->peek(socket->bytesAvailable());
        if (!head.contains("\r\n\r\n")) {
            return;
        }
        socket->readAll();
        lastHead_ = head;
        requestLines_ << head.left(head.indexOf("\r\n"));
        socket->write("HTTP/1.1 " + status_ + "\r\nContent-Type: application/json\r\n" +
                      "Content-Length: " + QByteArray::number(body_.size()) +
                      "\r\nConnection: close\r\n\r\n" + body_);
        socket->disconnectFromHost();
    }

    QTcpServer server_;
    QByteArray status_ = QByteArrayLiteral("200 OK");
    QByteArray body_ = QByteArrayLiteral(R"({"errors":[]})");
    QByteArrayList requestLines_;
    QByteArray lastHead_;
};

#endif  // FAKERESTDEVICE_H
