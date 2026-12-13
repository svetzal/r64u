#include "irestclient.h"

IRestClient::IRestClient(QObject *parent) : IErrorEmitter(parent)
{
    // Forward operationFailed to the uniform IErrorEmitter signal
    connect(this, &IRestClient::operationFailed, this,
            [this](const QString &operation, const QString &error) {
                emit errorReported(ErrorCategory::FileOperation, ErrorSeverity::Warning,
                                   tr("%1 failed").arg(operation), error);
            });
    // connectionError is left to DeviceConnectionManager, which knows whether it ends an
    // attempt to connect, a connection or neither, and reports it once
}
