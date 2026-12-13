#ifndef FAKERESTDEVICE_H
#define FAKERESTDEVICE_H

#include <QByteArray>
#include <QByteArrayList>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

#include <utility>

/**
 * @brief Stands in for a device's REST API on an ephemeral localhost port.
 *
 * Records each request and gives every request the same canned answer, at once or when told to.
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

    /// Keeps requests waiting until releaseAnswers().
    void holdAnswers() { holding_ = true; }

    /// Answers the requests that wait, in the order they came, and later ones at once.
    void releaseAnswers()
    {
        holding_ = false;
        for (QTcpSocket *socket : std::exchange(waiting_, {})) {
            if (socket->state() == QAbstractSocket::ConnectedState) {
                sendAnswer(socket);
            }
        }
    }

    /// The request lines received, e.g. "PUT /v1/streams/video:stop HTTP/1.1".
    [[nodiscard]] QByteArrayList requestLines() const { return requestLines_; }
    [[nodiscard]] QByteArray lastHead() const { return lastHead_; }
    [[nodiscard]] QByteArray lastBody() const { return lastBody_; }

private:
    static qsizetype contentLength(const QByteArray &head)
    {
        const QByteArray Field = QByteArrayLiteral("\r\ncontent-length:");
        const QByteArray lower = head.toLower();
        const qsizetype start = lower.indexOf(Field);
        if (start < 0) {
            return 0;
        }
        const qsizetype end = lower.indexOf("\r\n", start + 2);
        return lower.mid(start + Field.size(), end < 0 ? -1 : end - start - Field.size())
            .trimmed()
            .toLongLong();
    }

    void answer(QTcpSocket *socket)
    {
        const QByteArray HeadEnd = QByteArrayLiteral("\r\n\r\n");
        const QByteArray request = socket->peek(socket->bytesAvailable());
        const qsizetype headSize = request.indexOf(HeadEnd);
        if (headSize < 0) {
            return;
        }
        const QByteArray head = request.left(headSize);
        const QByteArray body = request.mid(headSize + HeadEnd.size());
        if (body.size() < contentLength(head)) {
            return;
        }
        socket->readAll();
        lastHead_ = head;
        lastBody_ = body;
        requestLines_ << head.left(head.indexOf("\r\n"));
        if (holding_) {
            waiting_ << socket;
        } else {
            sendAnswer(socket);
        }
    }

    void sendAnswer(QTcpSocket *socket)
    {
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
    QByteArray lastBody_;
    bool holding_ = false;
    QList<QTcpSocket *> waiting_;
};

#endif  // FAKERESTDEVICE_H
