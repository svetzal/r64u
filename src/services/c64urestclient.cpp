#include "c64urestclient.h"

#include "core/networkerrorutils.h"
#include "core/restresponsecore.h"
#include "utils/logging.h"

#include <QJsonDocument>
#include <QTimer>
#include <QUrlQuery>

namespace {

/// Marks a checkDrives() among the pending operations; never reported to anyone.
constexpr QLatin1String DriveCheck("driveCheck");

}  // namespace

C64URestClient::C64URestClient(QObject *parent)
    : IRestClient(parent), networkManager_(new QNetworkAccessManager(this))
{
    connect(networkManager_, &QNetworkAccessManager::finished, this,
            &C64URestClient::onReplyFinished);
}

C64URestClient::~C64URestClient() = default;

void C64URestClient::setHost(const QString &host)
{
    abandonRequests(DriveCheck);
    host_ = host;
    // Remove trailing slash if present
    if (host_.endsWith('/')) {
        host_.chop(1);
    }
    // Add http:// if no scheme present
    if (!host_.startsWith("http://") && !host_.startsWith("https://")) {
        host_ = "http://" + host_;
    }
}

void C64URestClient::setPassword(const QString &password)
{
    password_ = password;
}

QNetworkRequest C64URestClient::createRequest(const QString &endpoint) const
{
    return createRequest({host_, password_}, endpoint);
}

QNetworkRequest C64URestClient::createRequest(const Device &device, const QString &endpoint)
{
    QUrl url(device.host + endpoint);
    QNetworkRequest request(url);

    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    // Set request timeout
    request.setTransferTimeout(RequestTimeoutMs);

    if (!device.password.isEmpty()) {
        request.setRawHeader("X-Password", device.password.toUtf8());
    }

    return request;
}

void C64URestClient::sendGetRequest(const QString &endpoint, const QString &operation)
{
    QNetworkRequest request = createRequest(endpoint);
    QNetworkReply *reply = networkManager_->get(request);
    pendingOperations_[reply] = operation;
}

void C64URestClient::sendPutRequest(const QString &endpoint, const QString &operation,
                                    const QByteArray &data)
{
    QNetworkRequest request = createRequest(endpoint);
    QNetworkReply *reply = networkManager_->put(request, data);
    pendingOperations_[reply] = operation;
}

void C64URestClient::sendPostRequest(const QString &endpoint, const QString &operation,
                                     const QByteArray &data, const QString &contentType)
{
    QNetworkRequest request = createRequest(endpoint);
    request.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    QNetworkReply *reply = networkManager_->post(request, data);
    pendingOperations_[reply] = operation;
}

void C64URestClient::abandonRequests(const QString &operation)
{
    const QList<QNetworkReply *> replies = pendingOperations_.keys(operation);
    for (QNetworkReply *reply : replies) {
        pendingOperations_.remove(reply);  // so that its end is not reported
        reply->abort();
    }
}

// Device information

void C64URestClient::getVersion()
{
    sendGetRequest("/v1/version", "version");
}

void C64URestClient::getInfo()
{
    abandonRequests(QStringLiteral("info"));
    sendGetRequest("/v1/info", "info");
}

// Runners

void C64URestClient::playSid(const QString &filePath, int songNumber)
{
    QString endpoint = "/v1/runners:sidplay?file=" + QUrl::toPercentEncoding(filePath);
    if (songNumber >= 0) {
        endpoint += "&songnr=" + QString::number(songNumber);
    }
    sendPutRequest(endpoint, "playSid");
}

void C64URestClient::playMod(const QString &filePath)
{
    QString endpoint = "/v1/runners:modplay?file=" + QUrl::toPercentEncoding(filePath);
    sendPutRequest(endpoint, "playMod");
}

void C64URestClient::loadPrg(const QString &filePath)
{
    QString endpoint = "/v1/runners:load_prg?file=" + QUrl::toPercentEncoding(filePath);
    sendPutRequest(endpoint, "loadPrg");
}

void C64URestClient::runPrg(const QString &filePath)
{
    QString endpoint = "/v1/runners:run_prg?file=" + QUrl::toPercentEncoding(filePath);
    sendPutRequest(endpoint, "runPrg");
}

void C64URestClient::runCrt(const QString &filePath)
{
    QString endpoint = "/v1/runners:run_crt?file=" + QUrl::toPercentEncoding(filePath);
    sendPutRequest(endpoint, "runCrt");
}

// Drive control

void C64URestClient::getDrives()
{
    abandonRequests(DriveCheck);
    sendGetRequest("/v1/drives", "drives");
}

void C64URestClient::checkDrives()
{
    if (!pendingOperations_.keys(DriveCheck).isEmpty()) {
        return;
    }
    QNetworkRequest request = createRequest("/v1/drives");
    request.setTransferTimeout(DriveCheckTimeoutMs);
    pendingOperations_[networkManager_->get(request)] = DriveCheck;
}

void C64URestClient::onDriveCheckFinished(QNetworkReply *reply)
{
    QJsonObject json;
    const QString error = readReply(reply, json);
    if (!error.isEmpty() || !json["drives"].isArray()) {
        qCDebug(LogDevice) << "REST drive check failed:" << error;
        return;
    }
    emit drivesChecked(restresponse::parseDrivesResponse(json));
}

void C64URestClient::mountImage(const QString &drive, const QString &imagePath, const QString &mode)
{
    abandonRequests(DriveCheck);
    QString endpoint = "/v1/drives/" + drive + ":mount?image=" + QUrl::toPercentEncoding(imagePath);
    if (!mode.isEmpty()) {
        endpoint += "&mode=" + mode;
    }
    sendPutRequest(endpoint, "mount");
}

void C64URestClient::unmountImage(const QString &drive)
{
    abandonRequests(DriveCheck);
    QString endpoint = "/v1/drives/" + drive + ":remove";
    sendPutRequest(endpoint, "unmount");
}

void C64URestClient::resetDrive(const QString &drive)
{
    QString endpoint = "/v1/drives/" + drive + ":reset";
    sendPutRequest(endpoint, "resetDrive");
}

// Machine control

void C64URestClient::resetMachine()
{
    sendPutRequest("/v1/machine:reset", "reset");
}

void C64URestClient::rebootMachine()
{
    sendPutRequest("/v1/machine:reboot", "reboot");
}

void C64URestClient::pauseMachine()
{
    sendPutRequest("/v1/machine:pause", "pause");
}

void C64URestClient::resumeMachine()
{
    sendPutRequest("/v1/machine:resume", "resume");
}

void C64URestClient::powerOffMachine()
{
    sendPutRequest("/v1/machine:poweroff", "poweroff");
}

void C64URestClient::pressMenuButton()
{
    sendPutRequest("/v1/machine:menu_button", "menuButton");
}

void C64URestClient::writeMem(const QString &address, const QByteArray &data)
{
    // Convert data to hex string
    QString hexData;
    for (char byte : data) {
        hexData += QString("%1").arg(static_cast<quint8>(byte), 2, 16, QChar('0'));
    }

    QString endpoint = QString("/v1/machine:writemem?address=%1&data=%2").arg(address, hexData);
    sendPutRequest(endpoint, "writeMem");
}

void C64URestClient::typeText(const QString &text)
{
    // C64 keyboard buffer is at $0277 (10 bytes max)
    // Character count is at $C6
    // For text longer than 10 chars, we need to send in chunks with delays
    constexpr int KeyboardBufferSize = 10;

    if (text.isEmpty()) {
        return;
    }

    // Convert ASCII to PETSCII (simple conversion for printable chars)
    auto toPetscii = [](const QString &str) -> QByteArray {
        QByteArray petscii;
        for (QChar c : str) {
            char ch = c.toLatin1();
            // Convert lowercase to uppercase (PETSCII uses uppercase)
            if (ch >= 'a' && ch <= 'z') {
                ch = ch - 'a' + 'A';
            }
            // Convert newline to RETURN (CHR$(13))
            else if (ch == '\n') {
                ch = 13;
            }
            petscii.append(ch);
        }
        return petscii;
    };

    // If text fits in buffer, send it directly
    if (text.length() <= KeyboardBufferSize) {
        QByteArray petscii = toPetscii(text);
        writeMem("0277", petscii);
        QByteArray count;
        count.append(static_cast<char>(petscii.size()));
        writeMem("c6", count);
        return;
    }

    // For longer text, send first chunk now, schedule rest with delays
    QString remaining = text;
    QString chunk = remaining.left(KeyboardBufferSize);
    remaining = remaining.mid(KeyboardBufferSize);

    QByteArray petscii = toPetscii(chunk);
    writeMem("0277", petscii);
    QByteArray count;
    count.append(static_cast<char>(petscii.size()));
    writeMem("c6", count);

    // Schedule remaining chunks with 200ms delays to let C64 consume buffer
    if (!remaining.isEmpty()) {
        QTimer::singleShot(200, this, [this, remaining]() { typeText(remaining); });
    }
}

void C64URestClient::sendInputEvents(const QList<c64inputcore::InputEvent> &events)
{
    const bool isForCurrentDevice = c64inputcore::pressesKeys(events) ||
                                    inputDevice_.host.isEmpty() || inputDevice_.host == host_;
    if (isForCurrentDevice) {
        inputDevice_ = {host_, password_};
    }

    QNetworkRequest request = createRequest(inputDevice_, "/v1/machine:input");
    request.setTransferTimeout(InputTimeoutMs);
    const QByteArray body =
        QJsonDocument(c64inputcore::toRequestBody(events)).toJson(QJsonDocument::Compact);
    pendingInputRequests_ << networkManager_->post(request, body);
}

void C64URestClient::onInputReplyFinished(QNetworkReply *reply)
{
    constexpr int NotFound = 404;
    constexpr int NotImplemented = 501;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString error = readTimedReply(reply);
    if (status == NotFound || status == NotImplemented) {
        qCDebug(LogDevice) << "REST input events are not supported:" << status << error;
        emit inputEventsUnsupported();
    } else if (!error.isEmpty()) {
        qCDebug(LogDevice) << "REST input events failed:" << status << error;
        emit inputEventsFailed(error);
    } else {
        emit inputEventsSent();
    }
}

// Streams

void C64URestClient::startStream(DeviceStream stream, const QString &target)
{
    streamingDevice_ = {host_, password_};
    sendStreamRequest({stream, true}, "start?ip=" + QUrl::toPercentEncoding(target, ":"));
}

void C64URestClient::stopStream(DeviceStream stream)
{
    sendStreamRequest({stream, false}, "stop");
}

void C64URestClient::sendStreamRequest(const StreamRequest &request, const QString &action)
{
    const QString name = request.stream == DeviceStream::Video ? "video" : "audio";
    const Device device =
        streamingDevice_.host.isEmpty() ? Device{host_, password_} : streamingDevice_;
    QNetworkReply *reply = networkManager_->put(
        createRequest(device, "/v1/streams/" + name + ":" + action), QByteArray());
    pendingStreamRequests_[reply] = request;
}

void C64URestClient::onStreamReplyFinished(const StreamRequest &request, QNetworkReply *reply)
{
    const QString error = readTimedReply(reply);
    if (error.isEmpty()) {
        if (request.isStart) {
            emit streamStarted(request.stream);
        } else {
            emit streamStopped(request.stream);
        }
        return;
    }
    qCDebug(LogDevice) << "REST stream" << (request.isStart ? "start" : "stop")
                       << "failed:" << error;
    if (request.isStart) {
        emit streamStartFailed(request.stream, error);
    } else {
        emit streamStopFailed(request.stream, error);
    }
}

// File operations

void C64URestClient::getFileInfo(const QString &path)
{
    QString endpoint = "/v1/files/" + QUrl::toPercentEncoding(path, "/") + ":info";
    sendGetRequest(endpoint, "fileInfo");
}

void C64URestClient::createD64(const QString &path, const QString &diskName, int tracks)
{
    QString endpoint = "/v1/files/" + QUrl::toPercentEncoding(path, "/") + ":create_d64";
    endpoint += "?tracks=" + QString::number(tracks);
    if (!diskName.isEmpty()) {
        endpoint += "&diskname=" + QUrl::toPercentEncoding(diskName);
    }
    sendPutRequest(endpoint, "createD64");
}

void C64URestClient::createD81(const QString &path, const QString &diskName)
{
    QString endpoint = "/v1/files/" + QUrl::toPercentEncoding(path, "/") + ":create_d81";
    if (!diskName.isEmpty()) {
        endpoint += "?diskname=" + QUrl::toPercentEncoding(diskName);
    }
    sendPutRequest(endpoint, "createD81");
}

// Configuration management

void C64URestClient::getConfigCategories()
{
    sendGetRequest("/v1/configs", "configCategories");
}

void C64URestClient::getConfigCategoryItems(const QString &category)
{
    // Use wildcard to get full item details including available options
    QString endpoint = "/v1/configs/" + QUrl::toPercentEncoding(category) + "/*";
    // Encode category in operation name for response routing
    sendGetRequest(endpoint, "configCategoryItems:" + category);
}

void C64URestClient::getConfigItem(const QString &category, const QString &item)
{
    QString endpoint =
        "/v1/configs/" + QUrl::toPercentEncoding(category) + "/" + QUrl::toPercentEncoding(item);
    // Encode category:item in operation name for response routing
    sendGetRequest(endpoint, "getConfigItem:" + category + ":" + item);
}

void C64URestClient::setConfigItem(const QString &category, const QString &item,
                                   const QVariant &value)
{
    QString endpoint = "/v1/configs/" + QUrl::toPercentEncoding(category) + "/" +
                       QUrl::toPercentEncoding(item) +
                       "?value=" + QUrl::toPercentEncoding(value.toString());
    // Encode category:item in operation name for response routing
    sendPutRequest(endpoint, "setConfigItem:" + category + ":" + item);
}

void C64URestClient::updateConfigsBatch(const QJsonObject &configs)
{
    QJsonDocument doc(configs);
    QByteArray data = doc.toJson(QJsonDocument::Compact);
    sendPostRequest("/v1/configs", "updateConfigs", data, "application/json");
}

void C64URestClient::saveConfigToFlash()
{
    sendPutRequest("/v1/configs:save_to_flash", "saveConfigToFlash");
}

void C64URestClient::loadConfigFromFlash()
{
    sendPutRequest("/v1/configs:load_from_flash", "loadConfigFromFlash");
}

void C64URestClient::resetConfigToDefaults()
{
    sendPutRequest("/v1/configs:reset_to_default", "resetConfigToDefaults");
}

// Response handling

QString C64URestClient::readReply(QNetworkReply *reply, QJsonObject &json)
{
    const QByteArray data = reply->readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    json = doc.object();
    const QString deviceErrors = restresponse::extractErrors(json).join("; ");

    if (reply->error() == QNetworkReply::NoError) {
        return doc.isObject() ? deviceErrors : QStringLiteral("Invalid JSON response");
    }
    if (!deviceErrors.isEmpty()) {
        return deviceErrors;
    }
    if (data.isEmpty() || doc.isObject()) {
        return reply->errorString();
    }
    // Not JSON, include raw response
    return reply->errorString() +
           " - Response: " + QString::fromUtf8(data).left(ErrorResponsePreviewLength);
}

QString C64URestClient::readTimedReply(QNetworkReply *reply)
{
    QJsonObject json;
    const QString error = readReply(reply, json);
    if (reply->error() == QNetworkReply::OperationCanceledError ||
        reply->error() == QNetworkReply::TimeoutError) {
        return tr("The device did not answer in time");
    }
    return error;
}

void C64URestClient::onReplyFinished(QNetworkReply *reply)
{
    reply->deleteLater();

    if (pendingStreamRequests_.contains(reply)) {
        onStreamReplyFinished(pendingStreamRequests_.take(reply), reply);
        return;
    }

    if (pendingInputRequests_.remove(reply)) {
        onInputReplyFinished(reply);
        return;
    }

    QString operation = pendingOperations_.take(reply);
    if (operation.isEmpty()) {
        return;
    }

    if (operation == DriveCheck) {
        onDriveCheckFinished(reply);
        return;
    }

    if (networkerror::isConnectionError(reply->error())) {
        emit connectionError(reply->errorString());
        return;
    }

    QJsonObject json;
    const QString error = readReply(reply, json);
    if (!error.isEmpty()) {
        qCDebug(LogDevice) << "REST error for" << operation << ":" << error;
        emit operationFailed(operation, error);
        return;
    }

    // Route to specific handler
    if (operation == "version") {
        emit versionReceived(restresponse::parseVersionResponse(json));
    } else if (operation == "info") {
        emit infoReceived(restresponse::parseInfoResponse(json));
    } else if (operation == "drives") {
        emit drivesReceived(restresponse::parseDrivesResponse(json));
    } else if (operation == "fileInfo") {
        auto fi = restresponse::parseFileInfoResponse(json);
        emit fileInfoReceived(fi.path, fi.size, fi.extension);
    } else if (operation == "configCategories") {
        emit configCategoriesReceived(restresponse::parseConfigCategoriesResponse(json));
    } else if (operation.startsWith("configCategoryItems:")) {
        QString category = operation.mid(20);  // Length of "configCategoryItems:"
        emit configCategoryItemsReceived(
            category, restresponse::parseConfigCategoryItemsResponse(category, json));
    } else if (operation.startsWith("getConfigItem:")) {
        // Parse category:item from operation name
        QString catItem = operation.mid(14);  // Length of "getConfigItem:"
        int colonPos = catItem.indexOf(':');
        if (colonPos > 0) {
            QString category = catItem.left(colonPos);
            QString item = catItem.mid(colonPos + 1);
            // Parse value from response - expects {"category": {"item": value}}
            QJsonObject categoryObj = json[category].toObject();
            QVariant value = categoryObj[item].toVariant();
            emit configItemReceived(category, item, value);
        }
        emit operationSucceeded(operation);
    } else if (operation.startsWith("setConfigItem:")) {
        // Parse category:item from operation name
        QString catItem = operation.mid(14);  // Length of "setConfigItem:"
        int colonPos = catItem.indexOf(':');
        if (colonPos > 0) {
            QString category = catItem.left(colonPos);
            QString item = catItem.mid(colonPos + 1);
            emit configItemSet(category, item);
        }
        emit operationSucceeded(operation);
    } else if (operation == "updateConfigs") {
        emit configsUpdated();
        emit operationSucceeded(operation);
    } else if (operation == "saveConfigToFlash") {
        emit configSavedToFlash();
        emit operationSucceeded(operation);
    } else if (operation == "loadConfigFromFlash") {
        emit configLoadedFromFlash();
        emit operationSucceeded(operation);
    } else if (operation == "resetConfigToDefaults") {
        emit configResetToDefaults();
        emit operationSucceeded(operation);
    } else {
        handleGenericResponse(operation, json);
    }
}

void C64URestClient::handleGenericResponse(const QString &operation, const QJsonObject &json)
{
    Q_UNUSED(json)
    emit operationSucceeded(operation);
}
