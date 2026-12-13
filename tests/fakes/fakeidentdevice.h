#ifndef FAKEIDENTDEVICE_H
#define FAKEIDENTDEVICE_H

#include <QByteArray>
#include <QByteArrayList>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QObject>
#include <QUdpSocket>

#include <utility>

/**
 * @brief Stands in for a device's ident service on an ephemeral localhost port.
 *
 * Records each request and gives every request the same answers.
 */
class FakeIdentDevice : public QObject
{
public:
    /// Where the request's token goes in an answer.
    static constexpr char TokenPlaceholder[] = "@TOKEN@";

    explicit FakeIdentDevice(QObject *parent = nullptr) : QObject(parent)
    {
        socket_.bind(QHostAddress::LocalHost, 0);
        connect(&socket_, &QUdpSocket::readyRead, this, [this]() {
            while (socket_.hasPendingDatagrams()) {
                answer(socket_.receiveDatagram());
            }
        });
    }

    [[nodiscard]] quint16 port() const { return socket_.localPort(); }

    /// Sets the datagrams sent for each request, in order.
    void setAnswers(QByteArrayList answers) { answers_ = std::move(answers); }

    [[nodiscard]] QByteArrayList requests() const { return requests_; }

private:
    void answer(const QNetworkDatagram &request)
    {
        requests_ << request.data();
        const QByteArray token = request.data().mid(4);  // after "json"
        for (QByteArray text : std::as_const(answers_)) {
            text.replace(TokenPlaceholder, token);
            socket_.writeDatagram(text, request.senderAddress(),
                                  static_cast<quint16>(request.senderPort()));
        }
    }

    QUdpSocket socket_;
    QByteArrayList answers_{
        R"({"product":"C64 Ultimate (V1.50) 1.2.1","your_string":"@TOKEN@","unique_id":"633661"})"};
    QByteArrayList requests_;
};

#endif  // FAKEIDENTDEVICE_H
